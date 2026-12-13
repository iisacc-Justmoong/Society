#include "Society/Native/NativeFileOpen.h"
#include "Society/Native/NativeFileOpenWindows_p.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shlobj.h>
#include <array>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>

using namespace std::chrono_literals;
static void check(bool value, const char *message) { if (!value) throw std::runtime_error(message); }
static std::string utf8(const std::wstring &value) {
    const auto size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
                                          static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
    check(size > 0, "encode test path");
    std::string result(static_cast<std::size_t>(size), '\0');
    check(WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()),
                              result.data(), size, nullptr, nullptr) == size, "encode test path");
    return result;
}
static void run() {
    using society::native::openNativeFile;
    using society::native::revealNativeFile;
    check(bool(openNativeFile("relative.txt")), "reject relative open path");
    check(bool(openNativeFile(std::string("C:/bad\0path", 11))), "reject embedded NUL");
    check(bool(openNativeFile(std::string("C:/bad\xff", 7))), "reject invalid UTF-8");
    check(bool(revealNativeFile("relative.txt")), "reject relative reveal path");
    check(bool(society::native::shareNativeFiles({})), "unsupported share must report an error");

    std::array<wchar_t, 32768> module{};
    const auto length = GetModuleFileNameW(nullptr, module.data(), static_cast<DWORD>(module.size()));
    check(length && length < module.size(), "locate test executable");
    const auto parent = std::filesystem::canonical(std::filesystem::path(std::wstring(module.data(), length))).parent_path();
    const auto fixture = parent / (L"native-open-test-한글 " + std::to_wstring(GetCurrentProcessId()));
    check(std::filesystem::create_directory(fixture), "create isolated open fixture");
    check(std::filesystem::canonical(fixture).parent_path() == parent, "open fixture stays inside build directory");
    struct Cleanup final {
        std::filesystem::path path, parent;
        ~Cleanup() {
            std::error_code error;
            if (std::filesystem::canonical(path, error).parent_path() != parent || error) return;
            for (int i = 0; i < 40 && std::filesystem::exists(path); ++i) {
                std::filesystem::remove_all(path, error);
                if (!error) break;
                error.clear(); std::this_thread::sleep_for(50ms);
            }
        }
    } cleanup{fixture, parent};
    const auto executable = fixture / L"열기 fixture.exe", marker = fixture / L"opened.txt";
    std::filesystem::copy_file(std::filesystem::path(SOCIETY_WINDOWS_FILE_OPEN_FIXTURE), executable);
    const auto generic = executable.generic_wstring();
    check(generic.find(L'/') != std::wstring::npos, "fixture uses forward separators");
    const auto shellPath = society::native::detail::windowsShellPath(utf8(generic));
    check(bool(shellPath), "validate the existing Unicode shell path");
    const auto apartment = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    check(SUCCEEDED(apartment), "initialize the test shell apartment");
    PIDLIST_ABSOLUTE item = nullptr;
    const auto parsed = SHParseDisplayName(shellPath->c_str(), nullptr, &item, 0, nullptr);
    const bool located = SUCCEEDED(parsed) && item;
    if (item) CoTaskMemFree(item);
    CoUninitialize();
    check(located, "the Windows shell can resolve the validated Unicode path");
    const auto oldSize = GetEnvironmentVariableW(L"SOCIETY_NATIVE_OPEN_TEST_MARKER", nullptr, 0);
    std::wstring previous(oldSize, L'\0');
    if (oldSize) previous.resize(GetEnvironmentVariableW(L"SOCIETY_NATIVE_OPEN_TEST_MARKER", previous.data(), oldSize));
    struct Restore final {
        std::wstring previous;
        bool hadValue;
        ~Restore() { SetEnvironmentVariableW(L"SOCIETY_NATIVE_OPEN_TEST_MARKER", hadValue ? previous.c_str() : nullptr); }
    } restore{previous, oldSize != 0};
    SetEnvironmentVariableW(L"SOCIETY_NATIVE_OPEN_TEST_MARKER", marker.c_str());
    check(!openNativeFile(utf8(generic)), "open the isolated executable through Windows Shell");
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    while (!std::filesystem::exists(marker) && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(10ms);
    check(std::filesystem::is_regular_file(marker), "the selected application actually started");
    check(bool(revealNativeFile(utf8((fixture / L"missing.txt").wstring()))), "missing reveal path must fail");
}
int main() {
    try { run(); return 0; }
    catch (const std::exception &error) { std::cerr << error.what() << '\n'; return 1; }
}
