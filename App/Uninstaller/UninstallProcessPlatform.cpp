#include "UninstallProcessPlatform.h"
#include "Shared/SocietyPathComparison.h"

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <fstream>
#include <string_view>
#include <system_error>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <tlhelp32.h>
#elif defined(__APPLE__)
#include <libproc.h>
#include <signal.h>
#include <sys/proc_info.h>
#include <unistd.h>
#elif defined(__linux__)
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace society::uninstall {
namespace {
namespace fs = std::filesystem;

bool relevantName(const fs::path &name, const std::vector<fs::path> &allowed) {
    return std::any_of(allowed.begin(), allowed.end(), [&](const auto &item) {
        const auto file = item.filename();
        return pathPrefix(file, name) && pathPrefix(name, file);
    });
}

#if defined(_WIN32)
/// Compares primary user SIDs, not process names or the user's display name.
bool sameUser(HANDLE process, bool &verified) {
    HANDLE ours = nullptr, theirs = nullptr;
    verified = false;
    if (!::OpenProcessToken(::GetCurrentProcess(), TOKEN_QUERY, &ours) ||
        !::OpenProcessToken(process, TOKEN_QUERY, &theirs)) {
        if (ours) ::CloseHandle(ours);
        if (theirs) ::CloseHandle(theirs);
        return false;
    }
    auto tokenUser = [](HANDLE token) {
        DWORD size = 0;
        ::GetTokenInformation(token, TokenUser, nullptr, 0, &size);
        std::vector<unsigned char> bytes(size);
        if (!size || !::GetTokenInformation(token, TokenUser, bytes.data(), size, &size)) bytes.clear();
        return bytes;
    };
    const auto left = tokenUser(ours), right = tokenUser(theirs);
    ::CloseHandle(ours); ::CloseHandle(theirs);
    if (left.empty() || right.empty()) return false;
    verified = true;
    return ::EqualSid(reinterpret_cast<const TOKEN_USER *>(left.data())->User.Sid,
                      reinterpret_cast<const TOKEN_USER *>(right.data())->User.Sid) != FALSE;
}
#endif
}

ProcessSnapshotResult observeSocietyProcesses(const std::vector<fs::path> &allowed) {
    ProcessSnapshotResult result;
    if (allowed.empty()) { result.error = "No validated Society executable paths were supplied."; return result; }
#if defined(_WIN32)
    const auto snapshot = ::CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) { result.error = "Cannot enumerate running processes."; return result; }
    PROCESSENTRY32W entry{}; entry.dwSize = sizeof(entry);
    if (!::Process32FirstW(snapshot, &entry)) {
        ::CloseHandle(snapshot); result.error = "Cannot read the process snapshot."; return result;
    }
    do {
        if (entry.th32ProcessID <= 1 || entry.th32ProcessID == ::GetCurrentProcessId() ||
            !relevantName(fs::path(entry.szExeFile), allowed)) continue;
        const auto process = ::OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, entry.th32ProcessID);
        if (!process) { result.error = "A matching process could not be inspected."; break; }
        bool verified = false;
        const bool owner = sameUser(process, verified);
        std::vector<wchar_t> path(32768);
        DWORD count = static_cast<DWORD>(path.size());
        const bool named = ::QueryFullProcessImageNameW(process, 0, path.data(), &count) != FALSE;
        const bool exited = ::WaitForSingleObject(process, 0) == WAIT_OBJECT_0;
        ::CloseHandle(process);
        if (!verified || !named) {
            if (exited) continue;
            result.error = "A matching process identity could not be verified."; break;
        }
        result.processes.push_back({entry.th32ProcessID, fs::path(std::wstring(path.data(), count)).lexically_normal(), owner});
    } while (::Process32NextW(snapshot, &entry));
    const auto last = ::GetLastError();
    ::CloseHandle(snapshot);
    if (!result.error.empty()) return result;
    if (last != ERROR_NO_MORE_FILES) { result.error = "The process snapshot ended unexpectedly."; return result; }
#elif defined(__APPLE__)
    int bytes = ::proc_listpids(PROC_ALL_PIDS, 0, nullptr, 0);
    if (bytes <= 0) { result.error = "Cannot enumerate running processes."; return result; }
    std::vector<pid_t> pids(static_cast<std::size_t>(bytes) / sizeof(pid_t) + 1024);
    bytes = ::proc_listpids(PROC_ALL_PIDS, 0, pids.data(), static_cast<int>(pids.size() * sizeof(pid_t)));
    if (bytes < 0 || static_cast<std::size_t>(bytes) >= pids.size() * sizeof(pid_t)) {
        result.error = "The process snapshot was incomplete."; return result;
    }
    pids.resize(static_cast<std::size_t>(bytes) / sizeof(pid_t));
    for (const auto pid : pids) {
        if (pid <= 1 || pid == ::getpid()) continue;
        struct proc_bsdinfo info{};
        if (::proc_pidinfo(pid, PROC_PIDTBSDINFO, 0, &info, sizeof(info)) != static_cast<int>(sizeof(info))) {
            char rawName[PROC_PIDPATHINFO_MAXSIZE]{};
            const auto length = ::proc_name(pid, rawName, sizeof(rawName));
            const std::string name = length > 0 ? std::string(rawName, static_cast<std::size_t>(length)) : std::string{};
            const bool possible = std::any_of(allowed.begin(), allowed.end(), [&](const auto &path) {
                const auto file = path.filename().string();
                return !name.empty() && (file.starts_with(name) || name.starts_with(file));
            });
            if (possible && (::kill(pid, 0) == 0 || errno == EPERM)) { result.error = "A matching process owner could not be verified."; return result; }
            continue;
        }
        char raw[PROC_PIDPATHINFO_MAXSIZE]{};
        const int length = ::proc_pidpath(pid, raw, sizeof(raw));
        if (length <= 0) {
            const std::string processName(info.pbi_comm);
            const bool possible = std::any_of(allowed.begin(), allowed.end(), [&](const auto &path) {
                const auto file = path.filename().string();
                return !processName.empty() && (file.starts_with(processName) || processName.starts_with(file));
            });
            if (possible && (::kill(pid, 0) == 0 || errno == EPERM)) { result.error = "A matching process identity could not be verified."; return result; }
            continue;
        }
        const fs::path path = fs::path(raw).lexically_normal();
        if (relevantName(path.filename(), allowed)) result.processes.push_back({static_cast<std::uint64_t>(pid), path, info.pbi_uid == ::geteuid()});
    }
#elif defined(__linux__)
    std::error_code error;
    fs::directory_iterator iterator("/proc", error), end;
    if (error) { result.error = "Cannot enumerate running processes."; return result; }
    for (; iterator != end; iterator.increment(error)) {
        if (error) { result.error = "The process snapshot was incomplete."; return result; }
        const auto name = iterator->path().filename().string();
        unsigned long pid = 0;
        const auto parsed = std::from_chars(name.data(), name.data() + name.size(), pid);
        if (parsed.ec != std::errc{} || parsed.ptr != name.data() + name.size() || pid <= 1 || pid == static_cast<unsigned long>(::getpid())) continue;
        struct stat info{};
        if (::stat(iterator->path().c_str(), &info) != 0) continue;
        auto path = fs::read_symlink(iterator->path() / "exe", error);
        if (error) {
            error.clear();
            std::ifstream comm(iterator->path() / "comm"); std::string nameText;
            std::getline(comm, nameText);
            const bool possible = std::any_of(allowed.begin(), allowed.end(), [&](const auto &candidate) {
                return !nameText.empty() && candidate.filename().string().starts_with(nameText);
            });
            if (possible) { result.error = "A matching process identity could not be verified."; return result; }
            continue;
        }
        auto text = path.native();
        constexpr std::string_view deleted = " (deleted)";
        if (text.ends_with(deleted)) { text.resize(text.size() - deleted.size()); path = fs::path(text); }
        if (relevantName(path.filename(), allowed)) result.processes.push_back({pid, path.lexically_normal(), info.st_uid == ::geteuid()});
    }
    if (error) { result.error = "The process snapshot was incomplete."; return result; }
#else
    result.error = "Process enumeration is unsupported on this platform."; return result;
#endif
    result.ok = true;
    return result;
}

} // namespace society::uninstall
