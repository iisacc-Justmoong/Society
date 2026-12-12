#include "NativeProductRemoval.h"
#include "NativeInstalledProduct.h"
#include "Society/Updates/ManagedApplicationWorker.h"

#include <iiUpdateManager/ApplicationLifecycle.h>
#include <iiUpdateManager/MacBundleTrust.h>

#import <AppKit/AppKit.h>
#import <Carbon/Carbon.h>
#include <cerrno>
#include <fcntl.h>
#include <optional>
#include <sys/stat.h>
#include <unistd.h>

namespace {
namespace fs = std::filesystem;
using namespace iisacc::updates::native;

/// Hold the selected directory's inode across signing checks and the move.
struct DirectoryHandle final {
    int fd = -1;
    ~DirectoryHandle() { if (fd >= 0) ::close(fd); }
};

bool sameDirectory(int fd, const fs::path &path) {
    struct stat held{}, observed{};
    return ::fstat(fd, &held) == 0 && ::lstat(path.c_str(), &observed) == 0 &&
        S_ISDIR(held.st_mode) && S_ISDIR(observed.st_mode) &&
        held.st_dev == observed.st_dev && held.st_ino == observed.st_ino;
}

/// Only a genuine operating-system permission refusal is eligible for an
/// interactive Finder retry. Other file errors remain ordinary failures.
bool permissionDenied(NSError *error) {
    NSError *current = error;
    for (int depth = 0; current && depth != 8; ++depth) {
        if ([current.domain isEqualToString:NSPOSIXErrorDomain] &&
            (current.code == EACCES || current.code == EPERM)) return true;
        if ([current.domain isEqualToString:NSCocoaErrorDomain] &&
            (current.code == NSFileWriteNoPermissionError || current.code == NSFileReadNoPermissionError)) return true;
        if (![current.userInfo[NSUnderlyingErrorKey] isKindOfClass:[NSError class]]) break;
        current = current.userInfo[NSUnderlyingErrorKey];
    }
    return false;
}

/// Finder can offer immediate deletion on volumes without a usable Trash.
/// Permit the interactive retry only when the OS identifies an existing,
/// writable Trash on the selected directory's own volume. No directory is
/// created here, and a symlink in place of the Trash itself is rejected.
bool recoverableTrashAvailable(NSURL *source, int directoryFd) {
    NSError *error = nil;
    NSURL *trash = [[NSFileManager defaultManager] URLForDirectory:NSTrashDirectory
        inDomain:NSUserDomainMask appropriateForURL:source create:NO error:&error];
    const char *path = trash.fileSystemRepresentation;
    struct stat held{}, trashStat{};
    return !error && path && ::fstat(directoryFd, &held) == 0 && ::lstat(path, &trashStat) == 0 &&
        S_ISDIR(trashStat.st_mode) && held.st_dev == trashStat.st_dev && ::access(path, W_OK | X_OK) == 0;
}

struct FinderTrashAttempt final {
    std::optional<fs::path> destination;
    bool uncertain = false;
};

/// Ask Finder to move the already selected path, allowing macOS to present its
/// own authorization UI. The path is an Apple-event argument, never script
/// source. This runs on the serialized removal worker and returns only Finder's
/// resulting path; the caller must verify the held inode before reporting it.
/// A timeout or unexpected scripting error is uncertain because Finder could
/// still finish later, even if the original path exists at the instant of error.
FinderTrashAttempt finderTrash(NSString *sourcePath) {
    @try {
        NSString *source = @"on movetotrash(sourcePath)\n"
            "tell application \"Finder\"\n"
            "with timeout of 3600 seconds\n"
            "set targetItem to (POSIX file sourcePath) as alias\n"
            "set trashResult to delete targetItem\n"
            "return POSIX path of (trashResult as alias)\n"
            "end timeout\n"
            "end tell\n"
            "end movetotrash";
        NSAppleScript *script = [[NSAppleScript alloc] initWithSource:source];
        NSAppleEventDescriptor *event = [NSAppleEventDescriptor appleEventWithEventClass:kASAppleScriptSuite
            eventID:kASSubroutineEvent targetDescriptor:nil returnID:kAutoGenerateReturnID transactionID:kAnyTransactionID];
        [event setParamDescriptor:[NSAppleEventDescriptor descriptorWithString:@"movetotrash"] forKeyword:keyASSubroutineName];
        NSAppleEventDescriptor *arguments = [NSAppleEventDescriptor listDescriptor];
        [arguments insertDescriptor:[NSAppleEventDescriptor descriptorWithString:sourcePath] atIndex:1];
        [event setParamDescriptor:arguments forKeyword:keyDirectObject];
        NSDictionary *error = nil;
        NSAppleEventDescriptor *reply = [script executeAppleEvent:event error:&error];
        if (error) {
            NSNumber *number = error[NSAppleScriptErrorNumber];
            const bool refused = number && (number.integerValue == userCanceledErr || number.integerValue == errAEEventNotPermitted);
            return {{}, !refused};
        }
        const char *path = reply.stringValue.fileSystemRepresentation;
        if (!path || !*path) return {{}, true};
        return {fs::path(path), false};
    } @catch (NSException *) {
        return {{}, true};
    }
}
}

ManagedProductRemovalResult removeNativeProduct(const NativeProductRemovalRequest &request) noexcept {
    using Result = ManagedProductRemovalResult;
    try {
        @autoreleasepool {
            const auto &target = request.target;
            const auto expectedName = target.id == "congregation" ? "Congregation"
                : target.id == "dreamscapes" ? "Dreamscapes" : "";
            const auto registeredId = registeredProductBundleId(target.id);
            const fs::path bundle(target.path);
            const auto parent = bundle.parent_path();
            if (*expectedName == '\0' || target.name != expectedName || target.bundleId != registeredId ||
                request.installedVersion.empty() || request.developerTeam.empty() ||
                !bundle.is_absolute() || bundle.lexically_normal() != bundle ||
                (bundle.filename() != std::string(expectedName) + ".app" &&
                 bundle.filename() != std::string("iisacc ") + expectedName + ".app") || !request.userApplications.is_absolute() ||
                (parent != fs::path("/Applications") && parent != request.userApplications &&
                 parent != request.userApplications / "iisacc")) return Result::invalid;
            std::error_code ec;
            if (fs::canonical(parent, ec) != parent || ec) return Result::invalid;
            DirectoryHandle directory{::open(bundle.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC)};
            if (directory.fd < 0 || !sameDirectory(directory.fd, bundle)) return Result::invalid;

            // A private Society-managed installation shares this gate with its
            // running app and update worker. Both locks exclude scheduling and
            // application for the entire Trash transaction.
            const bool gateDeclared = managedApplicationSupportsGate(bundle);
            std::optional<ApplicationLease> scheduler, maintenance;
            if (gateDeclared && parent != fs::path("/Applications")) {
                const auto gate = prepare_application_gate(bundle, target.id);
                if (!gate) return Result::invalid;
                auto scheduleLock = acquire_application_lease({*gate, ApplicationLeaseMode::scheduling});
                if (!scheduleLock) return Result::running;
                scheduler.emplace(std::move(*scheduleLock));
                auto activeLock = acquire_application_lease({*gate, ApplicationLeaseMode::maintenance});
                if (!activeLock) return Result::running;
                maintenance.emplace(std::move(*activeLock));
                const auto journal = fs::symlink_status(*gate / "transaction", ec);
                if ((!ec && (fs::exists(journal) || fs::is_symlink(journal))) ||
                    (ec && ec != std::errc::no_such_file_or_directory)) return Result::recoveryRequired;
            }

            const MacBundleTrust trust{registeredId, request.installedVersion, request.developerTeam};
            NSString *bundleId = [NSString stringWithUTF8String:registeredId.c_str()];
            NSString *sourcePath = [NSString stringWithUTF8String:bundle.c_str()];
            if (!bundleId || !sourcePath) return Result::invalid;
            bool uncertainMove = false;
            const ManagedProductRemovalServices services{
                [&] {
                    return sameDirectory(directory.fd, bundle) && managedApplicationSupportsGate(bundle) == gateDeclared &&
                        verify_mac_bundle_trust(bundle, trust) == MacBundleTrustResult::Verified &&
                        sameDirectory(directory.fd, bundle);
                },
                [&] { return [NSRunningApplication runningApplicationsWithBundleIdentifier:bundleId].count != 0; },
                [&]() -> ManagedProductTrashAttempt {
                    NSURL *destination = nil;
                    NSError *error = nil;
                    NSURL *source = [NSURL fileURLWithPath:sourcePath isDirectory:YES];
                    if (![[NSFileManager defaultManager] trashItemAtURL:source resultingItemURL:&destination error:&error]) {
                        uncertainMove = !sameDirectory(directory.fd, bundle);
                        return {!uncertainMove && permissionDenied(error) ? ManagedProductTrashAttempt::Status::permissionDenied
                                                                        : ManagedProductTrashAttempt::Status::failed, {}};
                    }
                    const char *value = destination.fileSystemRepresentation;
                    if (!value) { uncertainMove = true; return {ManagedProductTrashAttempt::Status::failed, {}}; }
                    return {ManagedProductTrashAttempt::Status::moved, fs::path(value)};
                },
                [&]() -> std::optional<fs::path> {
                    NSURL *source = [NSURL fileURLWithPath:sourcePath isDirectory:YES];
                    if (!recoverableTrashAvailable(source, directory.fd)) return std::nullopt;
                    const auto attempt = finderTrash(sourcePath);
                    if (!attempt.destination) uncertainMove = attempt.uncertain || !sameDirectory(directory.fd, bundle);
                    return attempt.destination;
                },
                [&](const fs::path &destination) {
                    struct stat original{};
                    const bool absent = ::lstat(bundle.c_str(), &original) != 0 && errno == ENOENT;
                    return absent && sameDirectory(directory.fd, destination);
                },
                [&](const fs::path &destination) {
                    return sameDirectory(directory.fd, destination) &&
                        ::renamex_np(destination.c_str(), bundle.c_str(), RENAME_EXCL) == 0 &&
                        sameDirectory(directory.fd, bundle);
                }};
            const auto result = removeManagedProduct(services);
            return uncertainMove ? Result::recoveryRequired : result;
        }
    } catch (...) { return Result::recoveryRequired; }
}
