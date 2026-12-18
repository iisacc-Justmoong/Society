#include "FirstLaunchMetrics.h"
#include <iiNetwork/Http.h>
#include <iiSDKCore/Runtime/EventLoop.h>
#include <chrono>
#include <memory>
#include <system_error>
#include <thread>
#include <utility>
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <appmodel.h>
#elif defined(__APPLE__)
#include <TargetConditionals.h>
#include <fcntl.h>
#include <mach-o/dyld.h>
#include <unistd.h>
#include <vector>
#endif

namespace first_launch_metrics {
namespace {

// A detached worker owns all its inputs. If detach itself fails, leave its
// joinable handle allocated rather than terminating the application or waiting.
template <typename Task>
void detach(Task&& task) noexcept {
    try {
        auto worker = std::make_unique<std::thread>(std::forward<Task>(task));
        try { worker->detach(); } catch (...) { (void)worker.release(); }
    } catch (...) {}
}

// Reject malformed dimensions and missing output paths before any I/O.
// CMake supplies numeric core versions, so this path never serializes user text.
bool valid(const Config& config) {
    if (config.marker.empty() || config.endpoint.empty() || config.app_version.size() > 64) return false;
    if (config.product != "dreamscapes" && config.product != "society" && config.product != "congregation") return false;
    if (config.platform != "macos" && config.platform != "windows") return false;
    // Product CMake versions are numeric SemVer core versions, so user data
    // cannot become JSON syntax or a prerelease/build identifier.
    std::size_t start = 0;
    for (int part = 0; part < 3; ++part) {
        const auto end = config.app_version.find('.', start);
        if ((part < 2 && end == std::string::npos) || (part == 2 && end != std::string::npos)) return false;
        const auto count = (end == std::string::npos ? config.app_version.size() : end) - start;
        if (!count || (count > 1 && config.app_version[start] == '0')) return false;
        for (std::size_t i = start; i < start + count; ++i)
            if (config.app_version[i] < '0' || config.app_version[i] > '9') return false;
        start += count + 1;
    }
    return true;
}

// Inspect only the current process distribution identity. The caller receives
// an empty value on an unsupported or indeterminate platform and must skip.
std::string direct_platform() {
#if defined(_WIN32)
    // Any Windows package identity is excluded, including Store packages and
    // packaged builds whose origin cannot be proven to be direct distribution.
    UINT32 length = 0;
    return GetCurrentPackageFullName(&length, nullptr) == APPMODEL_ERROR_NO_PACKAGE ? "windows" : "";
#elif defined(__APPLE__) && !TARGET_OS_IPHONE
    // Direct binaries must be inside a bundle and must not contain an App Store
    // receipt. Unknown executable or filesystem states fail closed.
    std::uint32_t size = 0;
    (void)_NSGetExecutablePath(nullptr, &size);
    if (!size || size > 1024 * 1024) return {};
    std::vector<char> buffer(size);
    if (_NSGetExecutablePath(buffer.data(), &size) != 0) return {};
    std::filesystem::path bundle(buffer.data());
    while (!bundle.empty() && bundle.extension() != ".app") {
        auto parent = bundle.parent_path();
        if (parent == bundle) return {};
        bundle = std::move(parent);
    }
    if (bundle.empty()) return {};
    std::error_code error;
    const bool receipt = std::filesystem::exists(bundle / "Contents" / "_MASReceipt" / "receipt", error);
    return !error && !receipt ? "macos" : "";
#else
    return {};
#endif
}

// Treat filesystem errors as an existing marker: uncertainty must not cause a
// report. The caller owns the path and no marker contents are read.
bool marker_exists(const std::filesystem::path& marker) {
    std::error_code error;
    const bool present = std::filesystem::exists(marker, error);
    return present || bool(error);
}

// Best-effort creation of an empty, exclusive marker in caller-owned settings.
// A failure is silent and allows the next process launch to retry.
void write_marker(const std::filesystem::path& marker) {
    std::error_code error;
    std::filesystem::create_directories(marker.parent_path(), error);
    if (error) return;
#if defined(_WIN32)
    const auto file = CreateFileW(marker.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                                  CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
#elif defined(__APPLE__)
    const int file = ::open(marker.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
    if (file >= 0) ::close(file);
#endif
}

// Run one bounded transport attempt on the worker-owned event loop. Redirects,
// cookies and proxies are disabled; only a completed 2xx response succeeds.
bool send(const Config& config, std::string_view body) {
    using namespace std::chrono_literals;
    ii::runtime::EventLoop loop;
    ii::network::Http http(loop);
    ii::network::HttpRequest request;
    request.url = config.endpoint;
    request.method = "POST";
    request.body = std::string(body);
    request.headers = {{"Content-Type", "application/json"}};
    request.timeout = 3s;
    request.connect_timeout = 3s;
    request.maximum_bytes = 1024;
    request.follow_redirects = false;
    request.enable_cookies = false;
    request.proxy.type = ii::network::ProxyType::disabled;
    int result = -1;
    if (!http.start(std::move(request), [&result](ii::network::HttpResponse response) {
            result = response.ok() ? 1 : 0;
        })) return false;
    const auto deadline = std::chrono::steady_clock::now() + 3s;
    while (result < 0 && std::chrono::steady_clock::now() < deadline) {
        (void)loop.poll();
        std::this_thread::sleep_for(5ms);
    }
    http.cancel();
    return result == 1;
}

// Bind file and network operations to one attempt without retaining caller or
// UI state. Errors remain local and do not alter application startup or exit.
Result execute_native(const Config& config) noexcept {
    try {
        const auto marker = config.marker;
        Actions actions{
            .already_reported = [marker] { return marker_exists(marker); },
            .send = [&config](std::string_view body) { return send(config, body); },
            .mark_reported = [marker] { write_marker(marker); }
        };
        return execute(config, actions);
    } catch (...) { return Result::failed; }
}

} // namespace

// Orchestrate the injected operations in order; only 2xx permits a marker
// attempt. Invalid, disabled, or previously reported configurations do no I/O.
Result execute(const Config& config, const Actions& actions) noexcept {
    try {
        if (!config.enabled || !config.direct_distribution || !valid(config) ||
            !actions.already_reported || !actions.send || !actions.mark_reported)
            return Result::skipped;
        if (actions.already_reported()) return Result::skipped;
        const auto body = "{\"product\":\"" + config.product + "\",\"platform\":\"" + config.platform +
            "\",\"app_version\":\"" + config.app_version + "\"}";
        if (!actions.send(body)) return Result::failed;
        actions.mark_reported();
        return Result::reported;
    } catch (...) { return Result::failed; }
}

// Move the supplied data and callbacks into a detached worker; this function
// never waits and callers must give callbacks independent lifetimes.
void schedule(Config config, Actions actions) noexcept {
    if (!config.enabled || !config.direct_distribution) return;
    try {
        detach([config = std::move(config), actions = std::move(actions)] {
            (void)execute(config, actions);
        });
    } catch (...) {}
}

// Resolve distribution identity and run the native attempt on a worker that
// owns its configuration and cannot call back into the application UI.
void schedule_native(Config config) noexcept {
    if (!config.enabled || !config.direct_distribution) return;
    try {
        detach([config = std::move(config)]() mutable {
            try {
                config.platform = direct_platform();
                (void)execute_native(config);
            } catch (...) {}
        });
    } catch (...) {}
}
#ifdef IISACC_FIRST_LAUNCH_TESTING
Result execute_native_for_test(const Config& config) noexcept { return execute_native(config); }
void schedule_native_for_test(Config config) noexcept {
    if (!config.enabled || !config.direct_distribution) return;
    try { detach([config = std::move(config)] { (void)execute_native(config); }); } catch (...) {}
}
#endif
} // namespace first_launch_metrics
