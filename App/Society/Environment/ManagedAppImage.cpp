#include "ManagedAppImage.h"

#include <system_error>
#if defined(__APPLE__)
#include <TargetConditionals.h>
#if !TARGET_OS_IPHONE
#include <cerrno>
#include <fcntl.h>
#include <stdio.h>
#include <sys/stat.h>
#include <sys/stdio.h>
#include <unistd.h>
#endif
#endif

namespace {
namespace fs = std::filesystem;

// The platform's exclusive rename is the publication boundary: a concurrent
// creation must not silently replace the user's existing app, even if it is an
// empty directory. Unknown platforms fail rather than use a lossy fallback.
enum class Publish { done, exists, failed };
Publish publishExclusive(const fs::path &from, const fs::path &to) noexcept {
#if defined(__APPLE__) && !TARGET_OS_IPHONE
    if (::renameatx_np(AT_FDCWD, from.c_str(), AT_FDCWD, to.c_str(), RENAME_EXCL) == 0) return Publish::done;
    return errno == EEXIST || errno == ENOTEMPTY ? Publish::exists : Publish::failed;
#else
    (void)from; (void)to;
    return Publish::failed;
#endif
}

#if defined(__APPLE__) && !TARGET_OS_IPHONE
bool sameObject(const struct stat &a, const struct stat &b) noexcept {
    return a.st_dev == b.st_dev && a.st_ino == b.st_ino && S_ISDIR(b.st_mode);
}
#endif

bool plainParent(const fs::path &path) {
    std::error_code ec;
    const auto parent = path.parent_path();
    const auto status = fs::symlink_status(parent, ec);
    if (ec || !fs::is_directory(status) || fs::is_symlink(status) ||
        fs::canonical(parent, ec) != parent || ec) return false;
#if defined(__APPLE__) && !TARGET_OS_IPHONE
    struct stat info{};
    return ::lstat(parent.c_str(), &info) == 0 && info.st_uid == ::geteuid() && (info.st_mode & 0022) == 0;
#else
    return false;
#endif
}
}

bool ensurePrivateApplicationDirectory(const std::filesystem::path &directory) noexcept {
#if defined(__APPLE__) && !TARGET_OS_IPHONE
    try {
        std::error_code error;
        if (!directory.is_absolute() || directory.lexically_normal() != directory ||
            fs::canonical(directory.parent_path(), error) != directory.parent_path() || error) return false;
        if (::mkdir(directory.c_str(), 0700) != 0 && errno != EEXIST) return false;
        struct stat info{};
        return ::lstat(directory.c_str(), &info) == 0 && S_ISDIR(info.st_mode) &&
               info.st_uid == ::geteuid() && (info.st_mode & 0077) == 0 &&
               fs::canonical(directory, error) == directory && !error;
    } catch (...) { return false; }
#else
    (void)directory;
    return false;
#endif
}

bool ensureManagedApplicationDirectory(const std::filesystem::path &applications) noexcept {
#if defined(__APPLE__) && !TARGET_OS_IPHONE
    try {
        std::error_code error;
        if (!applications.is_absolute() || applications.lexically_normal() != applications ||
            fs::canonical(applications.parent_path(), error) != applications.parent_path() || error) return false;
        if (::mkdir(applications.c_str(), 0755) != 0 && errno != EEXIST) return false;
        struct stat info{};
        if (::lstat(applications.c_str(), &info) != 0 || !S_ISDIR(info.st_mode) ||
            info.st_uid != ::geteuid() || (info.st_mode & 0022) != 0 ||
            fs::canonical(applications, error) != applications || error) return false;
        return ensurePrivateApplicationDirectory(applications / "iisacc");
    } catch (...) { return false; }
#else
    (void)applications;
    return false;
#endif
}

ManagedAppImageResult installManagedAppImage(const ManagedAppImageRequest &request,
    const std::function<bool(const std::filesystem::path &)> &verify,
    const std::function<bool()> &beginPublication) {
    namespace fs = std::filesystem;
    bool published = false;
    try {
        if (!verify || !beginPublication || !request.image.is_absolute() || !request.stagedApplication.is_absolute() ||
            !request.destination.is_absolute() || request.stagedApplication == request.destination ||
            request.destination.extension() != ".app" || !plainParent(request.stagedApplication) ||
            !plainParent(request.destination)) return ManagedAppImageResult::invalid;
        std::error_code ec;
        const auto destinationStatus = fs::symlink_status(request.destination, ec);
        if (ec && ec != std::errc::no_such_file_or_directory) return ManagedAppImageResult::invalid;
        if (fs::exists(destinationStatus) || fs::is_symlink(destinationStatus)) return ManagedAppImageResult::targetExists;
        const auto restored = iisacc::updates::native::restore_application(
            request.image, request.identity, request.stagedApplication);
        if (!restored) return ManagedAppImageResult::imageRejected;
        if (!verify(request.stagedApplication)) return ManagedAppImageResult::untrusted;
#if defined(__APPLE__) && !TARGET_OS_IPHONE
        struct stat original{};
        if (::lstat(request.stagedApplication.c_str(), &original) != 0 || !S_ISDIR(original.st_mode))
            return ManagedAppImageResult::invalid;
#endif
        if (!beginPublication()) return ManagedAppImageResult::cancelled;
        const auto publication = publishExclusive(request.stagedApplication, request.destination);
        if (publication == Publish::exists) return ManagedAppImageResult::targetExists;
        if (publication != Publish::done) return ManagedAppImageResult::publishFailed;
        published = true;
        if (verify(request.destination)) return ManagedAppImageResult::installed;
        // Only the newly published tree is moved back; never delete a target
        // after an uncertain result or replace an unexpected staging path.
#if defined(__APPLE__) && !TARGET_OS_IPHONE
        struct stat observed{};
        if (::lstat(request.destination.c_str(), &observed) != 0 || !sameObject(original, observed))
            return ManagedAppImageResult::recoveryRequired;
#endif
        return publishExclusive(request.destination, request.stagedApplication) == Publish::done
            ? ManagedAppImageResult::untrusted : ManagedAppImageResult::recoveryRequired;
    } catch (...) { return published ? ManagedAppImageResult::recoveryRequired : ManagedAppImageResult::invalid; }
}
