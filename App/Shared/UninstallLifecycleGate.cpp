#include "UninstallLifecycleGate.h"
#if defined(_WIN32)
#include "UninstallWindowsFiles.h"
#endif

#include <cerrno>
#include <cstring>
#include <utility>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace society::uninstall {
namespace {
namespace fs = std::filesystem;

bool validPath(const fs::path &path) {
    return path.is_absolute() && path != path.root_path() && path.lexically_normal() == path &&
        path.native().find(typename fs::path::value_type{}) == fs::path::string_type::npos;
}

void closeHandles(std::vector<std::intptr_t> &handles) noexcept {
    for (auto it = handles.rbegin(); it != handles.rend(); ++it) {
#if defined(_WIN32)
        if (*it != -1) ::CloseHandle(reinterpret_cast<HANDLE>(*it));
#else
        if (*it >= 0) ::close(static_cast<int>(*it));
#endif
    }
    handles.clear();
}

#if defined(_WIN32)
bool safeHandle(HANDLE handle, bool directory, bool requireOwner) {
    BY_HANDLE_FILE_INFORMATION info{};
    if (!::GetFileInformationByHandle(handle, &info) ||
        (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
        bool(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != directory) return false;
    return !requireOwner || windows::isPrivateOwnedHandle(handle);
}
#endif
}

GateLease::GateLease(std::vector<std::intptr_t> handles) : handles_(std::move(handles)) {}
GateLease::~GateLease() { closeHandles(handles_); }
GateLease::GateLease(GateLease &&other) noexcept : handles_(std::move(other.handles_)) { other.handles_.clear(); }
GateLease &GateLease::operator=(GateLease &&other) noexcept {
    if (this != &other) { closeHandles(handles_); handles_ = std::move(other.handles_); other.handles_.clear(); }
    return *this;
}

LifecycleGate::LifecycleGate(fs::path lockPath) : lockPath_(std::move(lockPath)) {}

GateResult LifecycleGate::execute(GateMode mode) const {
    GateResult result;
    if (!validPath(lockPath_)) { result.error = "Invalid lifecycle gate path."; return result; }
    std::vector<std::intptr_t> handles;
#if defined(_WIN32)
    auto current = lockPath_.root_path();
    const auto parent = lockPath_.parent_path();
    for (const auto &part : parent.relative_path()) {
        current /= part;
        const auto directory = ::CreateFileW(current.c_str(), FILE_READ_ATTRIBUTES | READ_CONTROL,
            FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
            FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        if (directory == INVALID_HANDLE_VALUE || !safeHandle(directory, true, current == parent)) {
            if (directory != INVALID_HANDLE_VALUE) ::CloseHandle(directory);
            closeHandles(handles); result.error = "The lifecycle gate parent is unavailable or redirected."; return result;
        }
        handles.push_back(reinterpret_cast<std::intptr_t>(directory));
    }
    const auto file = ::CreateFileW(lockPath_.c_str(), GENERIC_READ | GENERIC_WRITE | READ_CONTROL,
        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (file == INVALID_HANDLE_VALUE || !safeHandle(file, false, true)) {
        if (file != INVALID_HANDLE_VALUE) ::CloseHandle(file);
        closeHandles(handles); result.error = "The lifecycle gate file is unavailable or unsafe."; return result;
    }
    handles.push_back(reinterpret_cast<std::intptr_t>(file));
    OVERLAPPED overlap{};
    const DWORD flags = LOCKFILE_FAIL_IMMEDIATELY | (mode == GateMode::Exclusive ? LOCKFILE_EXCLUSIVE_LOCK : 0);
    if (!::LockFileEx(file, flags, 0, 1, 0, &overlap)) {
        closeHandles(handles); result.error = "Another Society process holds the lifecycle gate."; return result;
    }
#else
    int directory = ::open("/", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (directory < 0) { result.error = "Cannot open the lifecycle gate root."; return result; }
    handles.push_back(directory);
    for (const auto &part : lockPath_.parent_path().relative_path()) {
        const auto name = part.string();
        if (name.empty() || name == "." || name == "..") {
            closeHandles(handles); result.error = "Invalid lifecycle gate component."; return result;
        }
        directory = ::openat(directory, name.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        if (directory < 0) {
            closeHandles(handles); result.error = "The lifecycle gate parent is unavailable or redirected."; return result;
        }
        handles.push_back(directory);
    }
    struct stat parent{};
    if (::fstat(directory, &parent) != 0 || parent.st_uid != ::geteuid() || (parent.st_mode & 0022) != 0) {
        closeHandles(handles); result.error = "The lifecycle gate parent is not private."; return result;
    }
    const auto name = lockPath_.filename().string();
    const int file = ::openat(directory, name.c_str(), O_RDWR | O_CREAT | O_NOFOLLOW | O_CLOEXEC, 0600);
    struct stat info{};
    if (file < 0 || ::fstat(file, &info) != 0 || !S_ISREG(info.st_mode) ||
        info.st_uid != ::geteuid() || (info.st_mode & 0077) != 0 || info.st_nlink != 1) {
        if (file >= 0) ::close(file);
        closeHandles(handles); result.error = "The lifecycle gate file is unavailable or unsafe."; return result;
    }
    handles.push_back(file);
    if (::flock(file, (mode == GateMode::Exclusive ? LOCK_EX : LOCK_SH) | LOCK_NB) != 0) {
        closeHandles(handles); result.error = "Another Society process holds the lifecycle gate."; return result;
    }
#endif
    result.ok = true;
    result.lease = GateLease(std::move(handles));
    return result;
}

} // namespace society::uninstall
