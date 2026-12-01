#include "UninstallInventory.h"
#include "SocietyPathComparison.h"
#if defined(_WIN32)
#include "UninstallLifecycleGate.h"
#include "UninstallWindowsFiles.h"
#endif

#include <iiJson/Json.h>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cerrno>
#include <cstring>
#include <limits>
#include <optional>
#include <string_view>
#include <thread>
#include <utility>

#if !defined(_WIN32)
#include <dirent.h>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#if defined(__APPLE__)
#include <sys/mount.h>
#endif
#endif

namespace society::uninstall {
namespace {
namespace fs = std::filesystem;
using Value = ii::json::Value;
constexpr std::size_t maxLedgerBytes = 1024 * 1024;
constexpr std::size_t maxEntries = 4096;

// Paths are compared by components, never by a string prefix. A protected
// drive blocks both a recorded descendant and an ancestor containing it.
bool validPath(const fs::path &path) {
    return path.is_absolute() && path != path.root_path() && path.lexically_normal() == path &&
        path.native().find(typename fs::path::value_type{}) == fs::path::string_type::npos;
}
bool allowedPath(const std::vector<fs::path> &allowed, const fs::path &path) {
    return validPath(path) && std::find(allowed.begin(), allowed.end(), path) != allowed.end();
}
bool protectedPath(const InventorySnapshot &snapshot, const fs::path &path) {
    return std::any_of(snapshot.protectedPaths.begin(), snapshot.protectedPaths.end(),
                       [&](const auto &item) { return pathsOverlap(item, path); });
}
std::string systemError(const char *action) { return std::string(action) + ": " + std::strerror(errno); }
std::string pathText(const fs::path &path) {
    const auto bytes = path.u8string();
    return std::string(reinterpret_cast<const char *>(bytes.data()), bytes.size());
}
fs::path pathFromText(const std::string &value) {
    return fs::path(std::u8string(reinterpret_cast<const char8_t *>(value.data()), value.size()));
}

std::string textField(const Value::Object &object, std::string_view key) {
    const auto it = object.find(key);
    if (it == object.end()) return {};
    const auto value = it->second.get<std::string>();
    return value ? value->get() : std::string{};
}
bool number(std::string_view value, std::uint64_t &out) {
    if (value.empty()) return false;
    const auto result = std::from_chars(value.data(), value.data() + value.size(), out);
    return result.ec == std::errc{} && result.ptr == value.data() + value.size();
}
bool decode(std::string_view bytes, InventorySnapshot &snapshot, std::string &error) {
    try {
    auto parsed = ii::json::parse(bytes);
    if (!parsed) { error = "The uninstall inventory is malformed."; return false; }
    auto root = parsed->get<Value::Object>();
    if (!root || root->get().size() != 3 || textField(root->get(), "version") != "1") {
        error = "The uninstall inventory has an unsupported format."; return false;
    }
    auto ownedValue = root->get().find("owned"), protectedValue = root->get().find("protected");
    if (ownedValue == root->get().end() || protectedValue == root->get().end()) {
        error = "The uninstall inventory is incomplete."; return false;
    }
    auto owned = ownedValue->second.get<Value::Array>();
    auto protectedItems = protectedValue->second.get<Value::Array>();
    if (!owned || !protectedItems || owned->get().size() > maxEntries || protectedItems->get().size() > maxEntries) {
        error = "The uninstall inventory exceeds its bounds."; return false;
    }
    for (const auto &value : protectedItems->get()) {
        auto entry = value.get<std::string>();
        if (!entry || !validPath(pathFromText(entry->get()))) { error = "Invalid protected path."; return false; }
        snapshot.protectedPaths.emplace_back(pathFromText(entry->get()));
    }
    for (const auto &value : owned->get()) {
        auto object = value.get<Value::Object>();
        if (!object || object->get().size() != 5) { error = "Invalid owned path record."; return false; }
        OwnedPath entry;
        entry.path = pathFromText(textField(object->get(), "path"));
        entry.purpose = textField(object->get(), "purpose");
        const auto kind = textField(object->get(), "kind");
        if (!validPath(entry.path) || entry.purpose.empty() || entry.purpose.size() > 256 ||
            (kind != "directory" && kind != "file") ||
            !number(textField(object->get(), "device"), entry.device) ||
            !number(textField(object->get(), "inode"), entry.inode)) {
            error = "Invalid owned path identity."; return false;
        }
        entry.directory = kind == "directory";
        snapshot.owned.push_back(std::move(entry));
    }
    return true;
    } catch (const std::exception &) { error = "The uninstall inventory contains an invalid path."; return false; }
}
bool encode(const InventorySnapshot &snapshot, std::string &bytes, std::string &error) {
    try {
        Value::Array owned, protectedItems;
        for (const auto &entry : snapshot.owned) {
            Value::Object object;
            object.emplace("path", Value(pathText(entry.path)));
            object.emplace("purpose", Value(entry.purpose));
            object.emplace("device", Value(std::to_string(entry.device)));
            object.emplace("inode", Value(std::to_string(entry.inode)));
            object.emplace("kind", Value(entry.directory ? "directory" : "file"));
            owned.emplace_back(std::move(object));
        }
        for (const auto &path : snapshot.protectedPaths) protectedItems.emplace_back(pathText(path));
        Value::Object object;
        object.emplace("version", Value("1"));
        object.emplace("owned", Value(std::move(owned)));
        object.emplace("protected", Value(std::move(protectedItems)));
        auto result = ii::json::stringify(Value(std::move(object)));
        if (!result || result->size() > maxLedgerBytes) { error = "Cannot encode the uninstall inventory."; return false; }
        bytes = std::move(*result);
        return true;
    } catch (const std::exception &) { error = "Cannot encode the uninstall inventory."; return false; }
}

#if !defined(_WIN32)
/// Owns one descriptor. The descriptor is never inherited by launched apps.
class Descriptor final {
public:
    Descriptor() = default;
    explicit Descriptor(int fd) : fd_(fd) {}
    ~Descriptor() { if (fd_ >= 0) ::close(fd_); }
    Descriptor(const Descriptor &) = delete;
    Descriptor &operator=(const Descriptor &) = delete;
    Descriptor(Descriptor &&other) noexcept : fd_(std::exchange(other.fd_, -1)) {}
    Descriptor &operator=(Descriptor &&other) noexcept {
        if (this != &other) { if (fd_ >= 0) ::close(fd_); fd_ = std::exchange(other.fd_, -1); }
        return *this;
    }
    [[nodiscard]] int get() const noexcept { return fd_; }
    [[nodiscard]] explicit operator bool() const noexcept { return fd_ >= 0; }
private:
    int fd_ = -1;
};

// Walk from the filesystem root without following any parent link. Callers
// receive a descriptor to the actual parent rather than a re-resolved path.
Descriptor openParent(const fs::path &path, std::string &name, std::string &error) {
    if (!validPath(path)) { error = "The path must be an absolute, normalized non-root path."; return {}; }
    Descriptor current(::open("/", O_RDONLY | O_DIRECTORY | O_CLOEXEC));
    if (!current) { error = systemError("Cannot open filesystem root"); return {}; }
    const auto parent = path.parent_path();
    for (const auto &part : parent.relative_path()) {
        const auto item = part.string();
        if (item.empty() || item == "." || item == "..") { error = "Invalid path component."; return {}; }
        Descriptor next(::openat(current.get(), item.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
        if (!next) { error = systemError("A parent directory is unavailable or redirected"); return {}; }
        current = std::move(next);
    }
    name = path.filename().string();
    if (name.empty() || name == "." || name == "..") { error = "Invalid path name."; return {}; }
    return current;
}

bool identityAt(int parent, const std::string &name, OwnedPath &entry, bool missingOkay,
                bool &missing, std::string &error) {
    struct stat info{};
    missing = false;
    if (::fstatat(parent, name.c_str(), &info, AT_SYMLINK_NOFOLLOW) != 0) {
        if (errno == ENOENT && missingOkay) { missing = true; return true; }
        error = systemError("Cannot inspect a recorded path"); return false;
    }
    if ((!S_ISDIR(info.st_mode) && !S_ISREG(info.st_mode)) || info.st_uid != ::geteuid()) {
        error = "A recorded path is redirected, unsupported, or owned by another user."; return false;
    }
    entry.device = static_cast<std::uint64_t>(info.st_dev);
    entry.inode = static_cast<std::uint64_t>(info.st_ino);
    entry.directory = S_ISDIR(info.st_mode);
    return true;
}
bool sameIdentity(const OwnedPath &a, const OwnedPath &b) {
    return a.device == b.device && a.inode == b.inode && a.directory == b.directory;
}

/// Filesystem device numbers alone cannot identify same-device bind mounts.
/// Keep the platform mount identifier with the open root, and fail closed if
/// the operating system cannot supply one for a child.
struct MountIdentity final {
#if defined(__APPLE__)
    fsid_t filesystem{};
    std::string mountPoint;
#else
    std::uint64_t mount = 0;
#endif
};
bool mountForDescriptor(int descriptor, MountIdentity &identity, std::string &error) {
#if defined(__APPLE__)
    struct statfs info{};
    if (::fstatfs(descriptor, &info) == 0) {
        identity.filesystem = info.f_fsid;
        identity.mountPoint = info.f_mntonname;
        return true;
    }
#elif defined(__linux__) && defined(STATX_MNT_ID) && defined(AT_EMPTY_PATH)
    struct statx info{};
    if (::statx(descriptor, "", AT_EMPTY_PATH | AT_NO_AUTOMOUNT, STATX_MNT_ID, &info) == 0 &&
        (info.stx_mask & STATX_MNT_ID)) {
        identity.mount = info.stx_mnt_id;
        return true;
    }
#else
    (void)descriptor; (void)identity;
#endif
    error = "The filesystem mount identity could not be verified.";
    return false;
}
bool sameMount(const MountIdentity &a, const MountIdentity &b) {
#if defined(__APPLE__)
    return std::memcmp(&a.filesystem, &b.filesystem, sizeof(a.filesystem)) == 0 && a.mountPoint == b.mountPoint;
#else
    return a.mount == b.mount;
#endif
}
bool mountForEntry(int directory, const std::string &name, const struct stat &entry,
                   const MountIdentity &expected, std::string &error) {
#if defined(__linux__) && defined(STATX_MNT_ID)
    struct statx info{};
    if (::statx(directory, name.c_str(), AT_SYMLINK_NOFOLLOW | AT_NO_AUTOMOUNT, STATX_MNT_ID, &info) != 0 ||
        !(info.stx_mask & STATX_MNT_ID) || info.stx_mnt_id != expected.mount) {
        error = "A mounted or unverifiable filesystem was found inside an owned directory."; return false;
    }
    return true;
#elif defined(__APPLE__)
    // Links and special files are unlinked as entries and are never opened as
    // directories. Ordinary files and directories must remain on this mount.
    if (!S_ISREG(entry.st_mode) && !S_ISDIR(entry.st_mode)) return true;
    const int flags = O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC | (S_ISDIR(entry.st_mode) ? O_DIRECTORY : 0);
    Descriptor child(::openat(directory, name.c_str(), flags));
    MountIdentity actual;
    if (!child || !mountForDescriptor(child.get(), actual, error) || !sameMount(actual, expected)) {
        if (error.empty()) error = "A mounted or unverifiable filesystem was found inside an owned directory.";
        return false;
    }
    return true;
#else
    (void)directory; (void)name; (void)entry; (void)expected;
    error = "Filesystem mount verification is unavailable on this platform."; return false;
#endif
}

// A private, same-directory lock serializes cooperating processes. The ledger
// is replaced atomically only after its complete contents have been flushed.
bool readLedger(int parent, const std::string &name, InventorySnapshot &snapshot, std::string &error) {
    Descriptor file(::openat(parent, name.c_str(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC));
    if (!file) {
        if (errno == ENOENT) return true;
        error = systemError("Cannot open the uninstall inventory"); return false;
    }
    struct stat info{};
    if (::fstat(file.get(), &info) != 0 || !S_ISREG(info.st_mode) || info.st_uid != ::geteuid() ||
        (info.st_mode & 0077) != 0 || info.st_size < 0 || static_cast<std::uint64_t>(info.st_size) > maxLedgerBytes) {
        error = "The uninstall inventory is not a private bounded file."; return false;
    }
    std::string bytes;
    char buffer[8192];
    for (;;) {
        const auto count = ::read(file.get(), buffer, sizeof(buffer));
        if (count < 0 && errno == EINTR) continue;
        if (count < 0) { error = systemError("Cannot read the uninstall inventory"); return false; }
        if (count == 0) break;
        if (bytes.size() + static_cast<std::size_t>(count) > maxLedgerBytes) {
            error = "The uninstall inventory exceeds its size limit."; return false;
        }
        bytes.append(buffer, static_cast<std::size_t>(count));
    }
    return decode(bytes, snapshot, error);
}
bool writeLedger(int parent, const std::string &name, const InventorySnapshot &snapshot, std::string &error) {
    std::string bytes;
    if (!encode(snapshot, bytes, error)) return false;
    std::string temp;
    Descriptor file;
    for (unsigned attempt = 0; attempt < 1024; ++attempt) {
        temp = "." + name + ".tmp-" + std::to_string(static_cast<unsigned long long>(::getpid())) + "-" + std::to_string(attempt);
        file = Descriptor(::openat(parent, temp.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600));
        if (file || errno != EEXIST) break;
    }
    if (!file) { error = systemError("Cannot create the uninstall inventory"); return false; }
    bool okay = true;
    std::size_t written = 0;
    while (written < bytes.size()) {
        const auto count = ::write(file.get(), bytes.data() + written, bytes.size() - written);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) { error = systemError("Cannot write the uninstall inventory"); okay = false; break; }
        written += static_cast<std::size_t>(count);
    }
    if (okay && ::fsync(file.get()) != 0) { error = systemError("Cannot flush the uninstall inventory"); okay = false; }
    if (okay && ::renameat(parent, temp.c_str(), parent, name.c_str()) != 0) {
        error = systemError("Cannot commit the uninstall inventory"); okay = false;
    }
    if (!okay) { (void)::unlinkat(parent, temp.c_str(), 0); return false; }
    if (::fsync(parent) != 0) { error = systemError("Cannot sync the uninstall inventory directory"); return false; }
    return true;
}

// Recursion stays relative to already-open descriptors. Links are unlinked as
// links and mounted children are rejected before traversal. No process or app
// lifecycle action is performed here.
bool eraseContents(int directory, dev_t device, const MountIdentity &mount, std::size_t depth, std::size_t &visited, std::string &error) {
    if (depth > 128) { error = "The owned tree is too deep."; return false; }
    const auto copy = ::dup(directory);
    if (copy < 0) { error = systemError("Cannot enumerate an owned directory"); return false; }
    DIR *stream = ::fdopendir(copy);
    if (!stream) { ::close(copy); error = systemError("Cannot enumerate an owned directory"); return false; }
    bool okay = true;
    errno = 0;
    while (auto *item = ::readdir(stream)) {
        const std::string name(item->d_name);
        if (name == "." || name == "..") continue;
        if (++visited > 1000000) { error = "The owned tree contains too many items."; okay = false; break; }
        struct stat before{};
        if (::fstatat(directory, name.c_str(), &before, AT_SYMLINK_NOFOLLOW) != 0) {
            error = systemError("An owned item changed during cleanup"); okay = false; break;
        }
        if (before.st_uid != ::geteuid()) {
            error = "An item in the owned tree belongs to another user."; okay = false; break;
        }
        if (before.st_dev != device) { error = "A mounted filesystem was found inside an owned directory."; okay = false; break; }
        if (!mountForEntry(directory, name, before, mount, error)) { okay = false; break; }
        if (S_ISDIR(before.st_mode)) {
            Descriptor child(::openat(directory, name.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
            struct stat opened{};
            if (!child || ::fstat(child.get(), &opened) != 0 || before.st_dev != opened.st_dev || before.st_ino != opened.st_ino ||
                !eraseContents(child.get(), device, mount, depth + 1, visited, error)) {
                if (error.empty()) error = "An owned directory changed during cleanup.";
                okay = false; break;
            }
            struct stat after{};
            if (::fstatat(directory, name.c_str(), &after, AT_SYMLINK_NOFOLLOW) != 0 ||
                after.st_dev != opened.st_dev || after.st_ino != opened.st_ino ||
                ::unlinkat(directory, name.c_str(), AT_REMOVEDIR) != 0) {
                error = "An owned directory could not be safely removed."; okay = false; break;
            }
        } else if (::unlinkat(directory, name.c_str(), 0) != 0) {
            error = systemError("An owned item could not be removed"); okay = false; break;
        }
        errno = 0;
    }
    if (okay && errno != 0) { error = systemError("Cannot finish enumerating an owned directory"); okay = false; }
    ::closedir(stream);
    return okay;
}
#endif

bool validate(const InventorySnapshot &snapshot, const std::vector<fs::path> &allowed, std::string &error) {
    if (snapshot.owned.size() > maxEntries || snapshot.protectedPaths.size() > maxEntries) {
        error = "Too many inventory records."; return false;
    }
    for (std::size_t i = 0; i < snapshot.owned.size(); ++i) {
        const auto &entry = snapshot.owned[i];
        if (!allowedPath(allowed, entry.path) || protectedPath(snapshot, entry.path) || entry.purpose.empty() || entry.inode == 0) {
            error = "A recorded path is outside the deletion policy or overlaps protected data."; return false;
        }
        for (std::size_t j = 0; j < i; ++j) if (pathsOverlap(entry.path, snapshot.owned[j].path)) {
            error = "Owned paths must not overlap."; return false;
        }
    }
    for (const auto &path : snapshot.protectedPaths) if (!validPath(path)) { error = "Invalid protected path."; return false; }
    return true;
}
}

DirectoryResult PrivateDirectory::execute(const fs::path &path) const {
    DirectoryResult result;
#if defined(_WIN32)
    return windows::prepareDirectory(path);
#else
    if (!validPath(path)) { result.error = "The private directory path is invalid."; return result; }
    Descriptor current(::open("/", O_RDONLY | O_DIRECTORY | O_CLOEXEC));
    if (!current) { result.error = systemError("Cannot open filesystem root"); return result; }
    auto currentPath = path.root_path();
    for (const auto &part : path.relative_path()) {
        currentPath /= part;
        const auto name = part.string();
        if (name.empty() || name == "." || name == "..") { result.error = "Invalid private directory component."; return result; }
        Descriptor next(::openat(current.get(), name.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
        if (!next && errno == ENOENT) {
            const bool created = ::mkdirat(current.get(), name.c_str(), 0700) == 0;
            if (!created && errno != EEXIST) {
                result.error = systemError("Cannot create the private inventory directory"); return result;
            }
            if (created && currentPath == path) result.created = true;
            next = Descriptor(::openat(current.get(), name.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
            if (next && ::fsync(current.get()) != 0) {
                result.error = systemError("Cannot sync the private inventory directory"); return result;
            }
        }
        if (!next) { result.error = systemError("A private directory is unavailable or redirected"); return result; }
        current = std::move(next);
    }
    struct stat info{};
    if (::fstat(current.get(), &info) != 0 || info.st_uid != ::geteuid() || (info.st_mode & 0022) != 0) {
        result.error = "The inventory directory is not private to its owner."; return result;
    }
    result.ok = true;
    return result;
#endif
}

OwnedIdentityResult OwnedIdentity::execute(const fs::path &path, bool missingOkay) const {
    OwnedIdentityResult result;
    if (!validPath(path)) { result.error = "The observed path is invalid."; return result; }
#if defined(_WIN32)
    auto observed = windows::identify(path, missingOkay);
    result.ok = observed.ok; result.missing = observed.missing;
    result.error = std::move(observed.error); result.value = std::move(observed.value);
#else
    std::string name;
    auto parent = openParent(path, name, result.error);
    if (!parent) return result;
    result.value.path = path;
    if (!identityAt(parent.get(), name, result.value, missingOkay, result.missing, result.error)) return result;
    result.ok = true;
#endif
    return result;
}

Inventory::Inventory(fs::path ledger, std::vector<fs::path> allowed, std::mutex &processMutex)
    : ledger_(std::move(ledger)), allowed_(std::move(allowed)), processMutex_(processMutex) {}

InventoryResult Inventory::execute(const InventoryCommand &command) const {
    InventoryResult result;
    const std::lock_guard processLock(processMutex_);
#if defined(_WIN32)
    std::optional<GateLease> lock;
    const auto lockPath = ledger_.parent_path() / (L"." + ledger_.filename().wstring() + L".lock");
    for (int attempt = 0; attempt < 300; ++attempt) {
        auto acquired = LifecycleGate(lockPath).execute(GateMode::Exclusive);
        if (acquired.ok) { lock.emplace(std::move(acquired.lease)); break; }
        if (attempt + 1 == 300) { result.error = acquired.error; return result; }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    const auto file = windows::readPrivateFile(ledger_, maxLedgerBytes);
    if (!file.ok) { result.error = file.error; return result; }
    if (!file.missing && !decode(file.bytes, result.snapshot, result.error)) return result;
    if (!validate(result.snapshot, allowed_, result.error)) return result;
    bool modified = false;
    if (command.operation == InventoryCommand::Operation::Protect) {
        if (!validPath(command.path)) { result.error = "The protected path is invalid."; return result; }
        if (std::find(result.snapshot.protectedPaths.begin(), result.snapshot.protectedPaths.end(), command.path) == result.snapshot.protectedPaths.end()) {
            result.snapshot.protectedPaths.push_back(command.path); modified = true;
        }
        modified = std::erase_if(result.snapshot.owned, [&](const auto &entry) { return pathsOverlap(entry.path, command.path); }) != 0 || modified;
    } else if (command.operation == InventoryCommand::Operation::RememberOwned) {
        if (!allowedPath(allowed_, command.path) || protectedPath(result.snapshot, command.path) ||
            command.purpose.empty() || command.purpose.size() > 256) {
            result.error = "The path is not a permitted Society-owned location."; return result;
        }
        auto observed = windows::identify(command.path, false);
        if (!observed.ok) { result.error = observed.error; return result; }
        auto entry = std::move(observed.value);
        entry.purpose = command.purpose;
        const auto existing = std::find_if(result.snapshot.owned.begin(), result.snapshot.owned.end(),
            [&](const auto &item) { return item.path == entry.path; });
        if (existing == result.snapshot.owned.end()) { result.snapshot.owned.push_back(std::move(entry)); modified = true; }
        else if (existing->device != entry.device || existing->inode != entry.inode || existing->directory != entry.directory) {
            result.error = "A previously recorded path has changed identity."; return result;
        }
    } else if (command.operation != InventoryCommand::Operation::Read) {
        result.error = "Unknown inventory operation."; return result;
    }
    if (!validate(result.snapshot, allowed_, result.error)) return result;
    if (modified) {
        std::string bytes;
        if (!encode(result.snapshot, bytes, result.error) || !windows::replacePrivateFile(ledger_, bytes, result.error)) return result;
    }
    result.ok = true;
    return result;
#else
    std::string name;
    auto parent = openParent(ledger_, name, result.error);
    if (!parent) return result;
    struct stat parentInfo{};
    if (::fstat(parent.get(), &parentInfo) != 0 || parentInfo.st_uid != ::geteuid() || (parentInfo.st_mode & 0022) != 0) {
        result.error = "The inventory directory is not private to its owner."; return result;
    }
    const auto lockName = "." + name + ".lock";
    Descriptor lock(::openat(parent.get(), lockName.c_str(), O_RDWR | O_CREAT | O_NOFOLLOW | O_CLOEXEC, 0600));
    struct stat lockInfo{};
    if (!lock) { result.error = systemError("Cannot open the uninstall inventory lock"); return result; }
    if (::fstat(lock.get(), &lockInfo) != 0 || !S_ISREG(lockInfo.st_mode) ||
        lockInfo.st_uid != ::geteuid() || (lockInfo.st_mode & 0077) != 0) {
        result.error = "The uninstall inventory lock is unavailable or unsafe."; return result;
    }
    if (::flock(lock.get(), LOCK_EX) != 0) { result.error = systemError("Cannot lock the uninstall inventory"); return result; }
    if (!readLedger(parent.get(), name, result.snapshot, result.error) || !validate(result.snapshot, allowed_, result.error)) return result;
    bool modified = false;
    if (command.operation == InventoryCommand::Operation::Protect) {
        if (!validPath(command.path)) { result.error = "The protected path is invalid."; return result; }
        if (std::find(result.snapshot.protectedPaths.begin(), result.snapshot.protectedPaths.end(), command.path) == result.snapshot.protectedPaths.end()) {
            result.snapshot.protectedPaths.push_back(command.path);
            modified = true;
        }
        // Selecting a shared drive inside an earlier app-owned root revokes the
        // broad authority before it can be used to remove the user's files.
        modified = std::erase_if(result.snapshot.owned, [&](const auto &entry) { return pathsOverlap(entry.path, command.path); }) != 0 || modified;
    } else if (command.operation == InventoryCommand::Operation::RememberOwned) {
        if (!allowedPath(allowed_, command.path) || protectedPath(result.snapshot, command.path) ||
            command.purpose.empty() || command.purpose.size() > 256) {
            result.error = "The path is not a permitted Society-owned location."; return result;
        }
        std::string leaf;
        auto targetParent = openParent(command.path, leaf, result.error);
        if (!targetParent) return result;
        OwnedPath entry; entry.path = command.path; entry.purpose = command.purpose;
        bool missing = false;
        if (!identityAt(targetParent.get(), leaf, entry, false, missing, result.error)) return result;
        const auto existing = std::find_if(result.snapshot.owned.begin(), result.snapshot.owned.end(),
            [&](const auto &item) { return item.path == entry.path; });
        if (existing == result.snapshot.owned.end()) { result.snapshot.owned.push_back(std::move(entry)); modified = true; }
        else if (!sameIdentity(*existing, entry)) { result.error = "A previously recorded path has changed identity."; return result; }
    } else if (command.operation != InventoryCommand::Operation::Read) {
        result.error = "Unknown inventory operation."; return result;
    }
    if (!validate(result.snapshot, allowed_, result.error)) return result;
    if (modified && !writeLedger(parent.get(), name, result.snapshot, result.error)) return result;
    result.ok = true;
    return result;
#endif
}

Cleaner::Cleaner(std::vector<fs::path> allowed) : allowed_(std::move(allowed)) {}

CleanupResult Cleaner::execute(const CleanupRequest &request) const {
    CleanupResult result;
    if (!request.confirmed || !request.quiesced) { result.error = "Cleanup requires confirmation and stopped Society processes."; return result; }
    if (!validate(request.snapshot, allowed_, result.error)) return result;
#if defined(_WIN32)
    for (const auto &record : request.snapshot.owned) {
        const auto observed = windows::identify(record.path, true);
        if (!observed.ok) { result.error = observed.error; return result; }
        if (!observed.missing && (record.device != observed.value.device || record.inode != observed.value.inode ||
                                  record.directory != observed.value.directory)) {
            result.error = "A recorded Society path has changed identity."; return result;
        }
    }
    for (const auto &record : request.snapshot.owned) {
        const auto observed = windows::identify(record.path, true);
        if (!observed.ok) { result.error = observed.error; return result; }
        if (observed.missing) continue;
        if (!windows::removeVerified(record, result.error)) return result;
        result.removed.push_back(record.path);
    }
    result.ok = true;
    return result;
#else
    // Preflight all roots before removing anything so a replaced target cannot
    // cause a partial removal of earlier entries.
    for (const auto &record : request.snapshot.owned) {
        std::string leaf;
        auto parent = openParent(record.path, leaf, result.error);
        if (!parent) return result;
        OwnedPath actual; bool missing = false;
        if (!identityAt(parent.get(), leaf, actual, true, missing, result.error)) return result;
        if (!missing && !sameIdentity(record, actual)) { result.error = "A recorded Society path has changed identity."; return result; }
    }
    for (const auto &record : request.snapshot.owned) {
        std::string leaf;
        auto parent = openParent(record.path, leaf, result.error);
        if (!parent) return result;
        OwnedPath actual; bool missing = false;
        if (!identityAt(parent.get(), leaf, actual, true, missing, result.error)) return result;
        if (missing) continue;
        if (!sameIdentity(record, actual)) { result.error = "A recorded Society path changed during cleanup."; return result; }
        if (record.directory) {
            Descriptor directory(::openat(parent.get(), leaf.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
            struct stat opened{};
            if (!directory || ::fstat(directory.get(), &opened) != 0 ||
                static_cast<std::uint64_t>(opened.st_dev) != record.device || static_cast<std::uint64_t>(opened.st_ino) != record.inode) {
                result.error = "A recorded Society directory changed during cleanup."; return result;
            }
            MountIdentity rootMount, parentMount;
            if (!mountForDescriptor(directory.get(), rootMount, result.error) ||
                !mountForDescriptor(parent.get(), parentMount, result.error) || !sameMount(rootMount, parentMount)) {
                if (result.error.empty()) result.error = "A recorded Society directory is a mount point.";
                return result;
            }
            std::size_t visited = 0;
            if (!eraseContents(directory.get(), opened.st_dev, rootMount, 0, visited, result.error)) return result;
            OwnedPath beforeRemoval; bool nowMissing = false;
            if (!identityAt(parent.get(), leaf, beforeRemoval, false, nowMissing, result.error) ||
                !sameIdentity(record, beforeRemoval) || ::unlinkat(parent.get(), leaf.c_str(), AT_REMOVEDIR) != 0) {
                if (result.error.empty()) result.error = "A Society directory could not be safely removed.";
                return result;
            }
        } else if (::unlinkat(parent.get(), leaf.c_str(), 0) != 0) {
            result.error = systemError("A Society file could not be removed"); return result;
        }
        result.removed.push_back(record.path);
    }
    result.ok = true;
    return result;
#endif
}
} // namespace society::uninstall
