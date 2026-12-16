#include "UninstallWindowsFiles.h"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <aclapi.h>

#include <algorithm>
#include <limits>
#include <utility>

namespace society::uninstall::windows {
namespace {
namespace fs = std::filesystem;

/// Owns one Win32 handle. Closing a handle also completes a pending deletion.
class Handle final {
public:
    Handle() = default;
    explicit Handle(HANDLE value) : value_(value) {}
    ~Handle() { if (value_ != INVALID_HANDLE_VALUE) ::CloseHandle(value_); }
    Handle(const Handle &) = delete;
    Handle &operator=(const Handle &) = delete;
    Handle(Handle &&other) noexcept : value_(std::exchange(other.value_, INVALID_HANDLE_VALUE)) {}
    Handle &operator=(Handle &&other) noexcept {
        if (this != &other) {
            if (value_ != INVALID_HANDLE_VALUE) ::CloseHandle(value_);
            value_ = std::exchange(other.value_, INVALID_HANDLE_VALUE);
        }
        return *this;
    }
    [[nodiscard]] HANDLE get() const { return value_; }
    [[nodiscard]] explicit operator bool() const { return value_ != INVALID_HANDLE_VALUE; }
private:
    HANDLE value_ = INVALID_HANDLE_VALUE;
};

bool ownedByCaller(HANDLE file) {
    PSID owner = nullptr;
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (::GetSecurityInfo(file, SE_FILE_OBJECT, OWNER_SECURITY_INFORMATION, &owner,
                          nullptr, nullptr, nullptr, &descriptor) != ERROR_SUCCESS) return false;
    HANDLE token = nullptr;
    bool matches = false;
    if (::OpenProcessToken(::GetCurrentProcess(), TOKEN_QUERY, &token)) {
        DWORD size = 0;
        ::GetTokenInformation(token, TokenUser, nullptr, 0, &size);
        std::vector<unsigned char> bytes(size);
        if (size && ::GetTokenInformation(token, TokenUser, bytes.data(), size, &size))
            matches = ::EqualSid(owner, reinterpret_cast<TOKEN_USER *>(bytes.data())->User.Sid) != FALSE;
        ::CloseHandle(token);
    }
    if (descriptor) ::LocalFree(descriptor);
    return matches;
}

bool infoFor(HANDLE file, BY_HANDLE_FILE_INFORMATION &info, bool directory, bool owner) {
    return ::GetFileInformationByHandle(file, &info) &&
        !(info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
        bool(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == directory &&
        (!owner || isPrivateOwnedHandle(file));
}

Handle openObject(const fs::path &path, DWORD access) {
    return Handle(::CreateFileW(path.c_str(), access, FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
}

// Holding every parent without FILE_SHARE_DELETE prevents replacement while
// later components are opened. Intermediate directories need not be owned by
// the user; the immediate parent of a ledger must be owned by the caller.
bool openParents(const fs::path &path, std::vector<Handle> &parents, bool privateParent, std::string &error) {
    auto current = path.root_path();
    const auto parent = path.parent_path();
    for (const auto &component : parent.relative_path()) {
        current /= component;
        auto opened = openObject(current, FILE_READ_ATTRIBUTES | READ_CONTROL);
        BY_HANDLE_FILE_INFORMATION info{};
        if (!opened || !infoFor(opened.get(), info, true, privateParent && current == parent)) {
            error = "A parent directory is unavailable, redirected, or not owned by this user.";
            return false;
        }
        parents.push_back(std::move(opened));
    }
    return !parents.empty();
}

OwnedPath identity(const fs::path &path, const BY_HANDLE_FILE_INFORMATION &info) {
    OwnedPath value;
    value.path = path;
    value.device = info.dwVolumeSerialNumber;
    value.inode = (static_cast<std::uint64_t>(info.nFileIndexHigh) << 32) | info.nFileIndexLow;
    value.directory = (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    return value;
}
bool same(const OwnedPath &expected, const BY_HANDLE_FILE_INFORMATION &actual) {
    const auto value = identity(expected.path, actual);
    return value.device == expected.device && value.inode == expected.inode && value.directory == expected.directory;
}

bool dispose(HANDLE handle, std::string &error) {
    FILE_DISPOSITION_INFO disposition{};
    disposition.DeleteFile = TRUE;
    if (::SetFileInformationByHandle(handle, FileDispositionInfo, &disposition, sizeof(disposition))) return true;
    error = "An owned item could not be removed.";
    return false;
}

// Enumerate one verified handle's path while the parent handles remain open.
// Reparse points are removed as links and are never traversed. The caller
// holds the process gate and shared-storage selection lock for this operation.
bool eraseContents(const fs::path &path, DWORD volume, std::size_t depth,
                   std::size_t &visited, std::string &error) {
    if (depth > 128) { error = "The owned tree is too deep."; return false; }
    WIN32_FIND_DATAW item{};
    const auto pattern = path / L"*";
    HANDLE search = ::FindFirstFileW(pattern.c_str(), &item);
    if (search == INVALID_HANDLE_VALUE) {
        if (::GetLastError() == ERROR_FILE_NOT_FOUND) return true;
        error = "Cannot enumerate an owned directory."; return false;
    }
    bool okay = true;
    do {
        const std::wstring name(item.cFileName);
        if (name == L"." || name == L"..") continue;
        if (++visited > 1000000) { error = "The owned tree contains too many items."; okay = false; break; }
        const auto child = path / name;
        const bool directory = (item.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        auto handle = openObject(child, DELETE | FILE_READ_ATTRIBUTES | READ_CONTROL |
            (directory ? FILE_LIST_DIRECTORY : 0));
        BY_HANDLE_FILE_INFORMATION info{};
        if (!handle || !::GetFileInformationByHandle(handle.get(), &info) ||
            info.dwVolumeSerialNumber != volume || !ownedByCaller(handle.get())) {
            error = "An owned item changed, crossed a volume, or is not owned by this user."; okay = false; break;
        }
        const bool redirected = (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
        const bool openedDirectory = (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        if (openedDirectory != directory) { error = "An owned item changed during cleanup."; okay = false; break; }
        if (openedDirectory && !redirected && !eraseContents(child, volume, depth + 1, visited, error)) {
            okay = false; break;
        }
        if (!dispose(handle.get(), error)) { okay = false; break; }
    } while (::FindNextFileW(search, &item));
    const auto last = ::GetLastError();
    if (okay && last != ERROR_NO_MORE_FILES) { error = "Cannot finish enumerating an owned directory."; okay = false; }
    ::FindClose(search);
    return okay;
}

bool inspectContents(const fs::path &path, DWORD volume, std::size_t depth,
                     std::size_t &visited, std::string &error) {
    if (depth > 128) { error = "The application package is too deep."; return false; }
    WIN32_FIND_DATAW item{};
    const auto pattern = path / L"*";
    HANDLE search = ::FindFirstFileW(pattern.c_str(), &item);
    if (search == INVALID_HANDLE_VALUE) {
        if (::GetLastError() == ERROR_FILE_NOT_FOUND) return true;
        error = "Cannot inspect the application package."; return false;
    }
    bool okay = true;
    do {
        const std::wstring name(item.cFileName);
        if (name == L"." || name == L"..") continue;
        if (++visited > 1000000) { error = "The application package contains too many items."; okay = false; break; }
        const auto child = path / name;
        const bool directory = (item.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        auto handle = openObject(child, FILE_READ_ATTRIBUTES | READ_CONTROL | (directory ? FILE_LIST_DIRECTORY : 0));
        BY_HANDLE_FILE_INFORMATION info{};
        if (!handle || !::GetFileInformationByHandle(handle.get(), &info) ||
            (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) || info.dwVolumeSerialNumber != volume ||
            bool(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != directory) {
            error = "The application package contains a redirected or inaccessible item."; okay = false; break;
        }
        if (directory && !inspectContents(child, volume, depth + 1, visited, error)) { okay = false; break; }
    } while (::FindNextFileW(search, &item));
    const auto last = ::GetLastError();
    if (okay && last != ERROR_NO_MORE_FILES) { error = "Cannot finish inspecting the application package."; okay = false; }
    ::FindClose(search);
    return okay;
}
}

bool isPrivateOwnedHandle(void *handle) {
    const auto file = static_cast<HANDLE>(handle);
    PSID owner = nullptr;
    PACL dacl = nullptr;
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (::GetSecurityInfo(file, SE_FILE_OBJECT, OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION,
                          &owner, nullptr, &dacl, nullptr, &descriptor) != ERROR_SUCCESS) return false;
    bool privateAccess = dacl && ownedByCaller(file);
    unsigned char systemBuffer[SECURITY_MAX_SID_SIZE]{}, adminBuffer[SECURITY_MAX_SID_SIZE]{};
    DWORD systemSize = sizeof(systemBuffer), adminSize = sizeof(adminBuffer);
    if (!::CreateWellKnownSid(WinLocalSystemSid, nullptr, systemBuffer, &systemSize) ||
        !::CreateWellKnownSid(WinBuiltinAdministratorsSid, nullptr, adminBuffer, &adminSize)) privateAccess = false;
    constexpr DWORD writeRights = GENERIC_ALL | GENERIC_WRITE | FILE_WRITE_DATA | FILE_APPEND_DATA |
        FILE_WRITE_EA | FILE_WRITE_ATTRIBUTES | FILE_DELETE_CHILD | DELETE | WRITE_DAC | WRITE_OWNER;
    for (DWORD index = 0; privateAccess && index < dacl->AceCount; ++index) {
        void *raw = nullptr;
        if (!::GetAce(dacl, index, &raw) || !raw) { privateAccess = false; break; }
        const auto *header = static_cast<const ACE_HEADER *>(raw);
        if (header->AceFlags & INHERIT_ONLY_ACE) continue;
        if (header->AceType == ACCESS_ALLOWED_ACE_TYPE) {
            const auto *ace = static_cast<const ACCESS_ALLOWED_ACE *>(raw);
            if (!(ace->Mask & writeRights)) continue;
            auto sid = const_cast<DWORD *>(&ace->SidStart);
            if (!::EqualSid(sid, owner) && !::EqualSid(sid, systemBuffer) && !::EqualSid(sid, adminBuffer))
                privateAccess = false;
        } else if (header->AceType != ACCESS_DENIED_ACE_TYPE && header->AceType != SYSTEM_AUDIT_ACE_TYPE) {
            // Unknown conditional/object grants cannot establish privacy.
            privateAccess = false;
        }
    }
    if (descriptor) ::LocalFree(descriptor);
    return privateAccess;
}

// %LOCALAPPDATA% on Windows commonly carries an inherited capability SID
// (S-1-15-3-*) with full control. Such an ACE makes isPrivateOwnedHandle reject
// a directory the user owns. Replace the directory's DACL with a protected one
// that grants full control only to the current user, SYSTEM and Administrators,
// and lets children (the gate lock, private files) inherit the same privacy.
// The caller has already verified that the directory is not redirected and is
// owned by the current user.
bool protectPrivateDirectory(const fs::path &path) {
    auto directory = openObject(path, WRITE_DAC | READ_CONTROL | FILE_READ_ATTRIBUTES);
    BY_HANDLE_FILE_INFORMATION info{};
    if (!directory || !::GetFileInformationByHandle(directory.get(), &info) ||
        (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
        !(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !ownedByCaller(directory.get())) return false;
    HANDLE token = nullptr;
    if (!::OpenProcessToken(::GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
    DWORD size = 0;
    ::GetTokenInformation(token, TokenUser, nullptr, 0, &size);
    std::vector<unsigned char> userBytes(size);
    const bool haveUser = size && ::GetTokenInformation(token, TokenUser, userBytes.data(), size, &size);
    ::CloseHandle(token);
    unsigned char systemBuffer[SECURITY_MAX_SID_SIZE]{}, adminBuffer[SECURITY_MAX_SID_SIZE]{};
    DWORD systemSize = sizeof(systemBuffer), adminSize = sizeof(adminBuffer);
    if (!haveUser || !::CreateWellKnownSid(WinLocalSystemSid, nullptr, systemBuffer, &systemSize) ||
        !::CreateWellKnownSid(WinBuiltinAdministratorsSid, nullptr, adminBuffer, &adminSize)) return false;
    PSID sids[3] = {reinterpret_cast<TOKEN_USER *>(userBytes.data())->User.Sid, systemBuffer, adminBuffer};
    EXPLICIT_ACCESSW entries[3]{};
    for (int index = 0; index < 3; ++index) {
        entries[index].grfAccessPermissions = FILE_ALL_ACCESS;
        entries[index].grfAccessMode = SET_ACCESS;
        entries[index].grfInheritance = SUB_CONTAINERS_AND_OBJECTS_INHERIT;
        entries[index].Trustee.TrusteeForm = TRUSTEE_IS_SID;
        entries[index].Trustee.TrusteeType = TRUSTEE_IS_UNKNOWN;
        entries[index].Trustee.ptstrName = static_cast<LPWSTR>(sids[index]);
    }
    PACL acl = nullptr;
    if (::SetEntriesInAclW(3, entries, nullptr, &acl) != ERROR_SUCCESS) return false;
    const DWORD status = ::SetSecurityInfo(directory.get(), SE_FILE_OBJECT,
        DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION, nullptr, nullptr, acl, nullptr);
    ::LocalFree(acl);
    return status == ERROR_SUCCESS;
}

DirectoryResult prepareDirectory(const fs::path &path) {
    DirectoryResult result;
    if (!path.is_absolute() || path == path.root_path() || path.lexically_normal() != path) {
        result.error = "Invalid private directory path."; return result;
    }
    std::vector<Handle> parents;
    auto current = path.root_path();
    for (const auto &component : path.relative_path()) {
        current /= component;
        auto opened = openObject(current, FILE_READ_ATTRIBUTES | READ_CONTROL);
        if (!opened && ::GetLastError() == ERROR_FILE_NOT_FOUND) {
            const bool created = ::CreateDirectoryW(current.c_str(), nullptr) != FALSE;
            if (!created && ::GetLastError() != ERROR_ALREADY_EXISTS) {
                result.error = "Cannot create the private directory."; return result;
            }
            if (created && current == path) result.created = true;
            opened = openObject(current, FILE_READ_ATTRIBUTES | READ_CONTROL);
        }
        BY_HANDLE_FILE_INFORMATION info{};
        if (opened && current == path) {
            // The final directory must be a real directory owned by this user.
            // Inherited ACEs from a parent such as %LOCALAPPDATA% (capability
            // SIDs) are removed by giving it an explicit protected DACL, so the
            // directory and later children stay private to this user.
            if (!infoFor(opened.get(), info, true, false) || !ownedByCaller(opened.get())) {
                result.error = "The private directory is unavailable, redirected, or not owned by this user."; return result;
            }
            opened = Handle();
            if (!protectPrivateDirectory(current)) {
                result.error = "The private directory is unavailable, redirected, or not owned by this user."; return result;
            }
            opened = openObject(current, FILE_READ_ATTRIBUTES | READ_CONTROL);
            if (!opened || !infoFor(opened.get(), info, true, true)) {
                result.error = "The private directory is unavailable, redirected, or not owned by this user."; return result;
            }
        } else if (!opened || !infoFor(opened.get(), info, true, false)) {
            result.error = "The private directory is unavailable, redirected, or not owned by this user."; return result;
        }
        parents.push_back(std::move(opened));
    }
    result.ok = !parents.empty();
    return result;
}

ReadResult readPrivateFile(const fs::path &path, std::size_t limit) {
    ReadResult result;
    std::vector<Handle> parents;
    if (!openParents(path, parents, true, result.error)) return result;
    auto file = openObject(path, GENERIC_READ | READ_CONTROL);
    if (!file) {
        if (::GetLastError() == ERROR_FILE_NOT_FOUND) { result.ok = true; result.missing = true; return result; }
        result.error = "Cannot open the private inventory."; return result;
    }
    BY_HANDLE_FILE_INFORMATION info{};
    LARGE_INTEGER size{};
    if (!infoFor(file.get(), info, false, true) || !::GetFileSizeEx(file.get(), &size) ||
        size.QuadPart < 0 || static_cast<unsigned long long>(size.QuadPart) > limit) {
        result.error = "The private inventory is redirected, unowned, or too large."; return result;
    }
    result.bytes.resize(static_cast<std::size_t>(size.QuadPart));
    std::size_t offset = 0;
    while (offset < result.bytes.size()) {
        DWORD count = 0;
        const auto remaining = std::min<std::size_t>(result.bytes.size() - offset, std::numeric_limits<DWORD>::max());
        if (!::ReadFile(file.get(), result.bytes.data() + offset, static_cast<DWORD>(remaining), &count, nullptr) || !count) {
            result.error = "Cannot read the complete private inventory."; return result;
        }
        offset += count;
    }
    result.ok = true;
    return result;
}

bool replacePrivateFile(const fs::path &path, const std::string &bytes, std::string &error) {
    std::vector<Handle> parents;
    if (!openParents(path, parents, true, error)) return false;
    fs::path temporary;
    Handle file;
    for (unsigned attempt = 0; attempt < 1024; ++attempt) {
        temporary = path.parent_path() / (L"." + path.filename().wstring() + L".tmp-" +
            std::to_wstring(::GetCurrentProcessId()) + L"-" + std::to_wstring(attempt));
        file = Handle(::CreateFileW(temporary.c_str(), GENERIC_WRITE | READ_CONTROL,
            0, nullptr, CREATE_NEW, FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
        if (file || ::GetLastError() != ERROR_FILE_EXISTS) break;
    }
    BY_HANDLE_FILE_INFORMATION info{};
    if (!file) { error = "Cannot create a private inventory file."; return false; }
    if (!infoFor(file.get(), info, false, true)) {
        file = Handle();
        (void)::DeleteFileW(temporary.c_str());
        error = "Cannot create a private inventory file."; return false;
    }
    bool okay = true;
    std::size_t offset = 0;
    while (offset < bytes.size()) {
        DWORD count = 0;
        const auto remaining = std::min<std::size_t>(bytes.size() - offset, std::numeric_limits<DWORD>::max());
        if (!::WriteFile(file.get(), bytes.data() + offset, static_cast<DWORD>(remaining), &count, nullptr) || !count) {
            okay = false; error = "Cannot write the private inventory."; break;
        }
        offset += count;
    }
    if (okay && !::FlushFileBuffers(file.get())) { okay = false; error = "Cannot flush the private inventory."; }
    file = Handle();
    if (okay && !::MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        okay = false; error = "Cannot commit the private inventory.";
    }
    if (!okay) (void)::DeleteFileW(temporary.c_str());
    return okay;
}

IdentityResult identify(const fs::path &path, bool missingOkay) {
    IdentityResult result;
    std::vector<Handle> parents;
    if (!openParents(path, parents, false, result.error)) return result;
    auto file = openObject(path, FILE_READ_ATTRIBUTES | READ_CONTROL);
    if (!file) {
        if (missingOkay && (::GetLastError() == ERROR_FILE_NOT_FOUND || ::GetLastError() == ERROR_PATH_NOT_FOUND)) {
            result.ok = true; result.missing = true; return result;
        }
        result.error = "Cannot inspect the owned path."; return result;
    }
    BY_HANDLE_FILE_INFORMATION info{};
    if (!::GetFileInformationByHandle(file.get(), &info) ||
        (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) || !ownedByCaller(file.get())) {
        result.error = "The owned path is redirected or not owned by this user."; return result;
    }
    result.value = identity(path, info);
    result.ok = true;
    return result;
}

bool removeVerified(const OwnedPath &expected, std::string &error) {
    std::vector<Handle> parents;
    if (!openParents(expected.path, parents, false, error)) return false;
    auto root = openObject(expected.path, DELETE | FILE_READ_ATTRIBUTES | READ_CONTROL |
        (expected.directory ? FILE_LIST_DIRECTORY : 0));
    if (!root) {
        if (::GetLastError() == ERROR_FILE_NOT_FOUND) return true;
        error = "Cannot open the owned path for removal."; return false;
    }
    BY_HANDLE_FILE_INFORMATION info{};
    if (!::GetFileInformationByHandle(root.get(), &info) ||
        (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) || !ownedByCaller(root.get()) || !same(expected, info)) {
        error = "The owned path changed before removal."; return false;
    }
    std::size_t visited = 0;
    if (expected.directory && !eraseContents(expected.path, info.dwVolumeSerialNumber, 0, visited, error)) return false;
    return dispose(root.get(), error);
}

bool verifyInstalledTree(const fs::path &path, std::string &error) {
    std::vector<Handle> parents;
    if (!openParents(path, parents, false, error)) return false;
    auto root = openObject(path, FILE_READ_ATTRIBUTES | READ_CONTROL | FILE_LIST_DIRECTORY);
    BY_HANDLE_FILE_INFORMATION info{};
    if (!root || !infoFor(root.get(), info, true, false)) {
        error = "The application package is unavailable or redirected."; return false;
    }
    std::size_t visited = 0;
    return inspectContents(path, info.dwVolumeSerialNumber, 0, visited, error);
}

} // namespace society::uninstall::windows
#endif
