#include "NativeWindowsDaemon.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <array>
#include <string>

namespace society::native {
namespace {
bool environmentSet(const wchar_t *name) {
    SetLastError(ERROR_SUCCESS);
    const auto size = GetEnvironmentVariableW(name, nullptr, 0);
    return size != 0 || GetLastError() != ERROR_ENVVAR_NOT_FOUND;
}
}
bool startWindowsBackend(const std::filesystem::path &applicationDirectory) {
    if (environmentSet(L"SOCIETY_DISABLE_BACKEND_AUTOSTART") ||
        environmentSet(L"SOCIETY_SKIP_DAEMON_AUTOSTART") ||
        (environmentSet(L"SOCIETY_TEST_OUTPUT_DIR") && !environmentSet(L"SOCIETY_LOCAL_BROKER_DIR"))) return false;
    const auto executable = applicationDirectory / L"SocietyDaemon.exe";
    std::error_code error;
    if (!executable.is_absolute() || !std::filesystem::is_regular_file(executable, error) || error) return false;
    const auto path = executable.wstring();
    auto command = L"\"" + path + L"\" --sync";
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(path.c_str(), command.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW, nullptr, applicationDirectory.c_str(), &startup, &process)) return false;
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return true;
}
bool startBundledWindowsBackend() {
    std::array<wchar_t, 32768> path{};
    const auto length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    if (!length || length >= path.size()) return false;
    return startWindowsBackend(std::filesystem::path(std::wstring(path.data(), length)).parent_path());
}
}
