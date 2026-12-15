#include "NativeWindowsDaemon.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "Society/Files/BackendServiceExecutable.h"
#include <QDir>
#include <QString>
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
    // Storage and the general backend client must select the same executable
    // from a colocated development tree or iiSDKBuilder's split product tree.
    // The resolver only inspects the supplied path; it does not start a process.
    const auto selected = society::backend::serviceExecutable(QString::fromStdWString(applicationDirectory.native()), true);
    if (selected.isEmpty()) return false;
    const std::filesystem::path executable(QDir::toNativeSeparators(selected).toStdWString());
    const auto path = executable.native();
    const auto workingDirectory = executable.parent_path().native();
    auto command = L"\"" + path + L"\" --sync";
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(path.c_str(), command.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW, nullptr, workingDirectory.c_str(), &startup, &process)) return false;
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
