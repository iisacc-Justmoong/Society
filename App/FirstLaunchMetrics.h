#pragma once

#include <filesystem>
#include <functional>
#include <string>
#include <string_view>

namespace first_launch_metrics {

// Values are supplied by the application. The marker belongs to its local
// settings directory and is never included in the request.
struct Config final {
    bool enabled = false;
    bool direct_distribution = false;
    std::filesystem::path marker;
    std::string product;
    std::string platform;
    std::string app_version;
    std::string endpoint;
};

// Injected operations let the caller control storage and transport ownership.
// They run sequentially on a worker and must not access UI-owned state.
struct Actions final {
    std::function<bool()> already_reported;
    std::function<bool(std::string_view)> send;
    std::function<void()> mark_reported;
};

// reported means a 2xx response was received; a failed marker write remains
// silent and can cause a later retry. No result is shown to the user.
enum class Result { skipped, failed, reported };

// Executes at most one attempt. Only a successful transport response permits
// the marker write. Exceptions are deliberately converted to silent failure.
[[nodiscard]] Result execute(const Config&, const Actions&) noexcept;

// Schedules the injected sequence without waiting for it. No caller state is
// retained: callbacks must own any data they use beyond the caller's lifetime.
void schedule(Config, Actions) noexcept;

// Uses an independent network event loop and the application's marker path.
// Store or unknown distribution identities fail closed. No UI callback or
// application-owned object is retained by the detached background operation.
void schedule_native(Config) noexcept;

#ifdef IISACC_FIRST_LAUNCH_TESTING
// Test seam for isolated loopback transports and temporary marker locations.
[[nodiscard]] Result execute_native_for_test(const Config&) noexcept;
void schedule_native_for_test(Config) noexcept;
#endif

} // namespace first_launch_metrics
