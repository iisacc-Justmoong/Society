#include "NativeProductRemoval.h"
#include "Society/Updates/ManagedApplicationWorker.h"
#include "Shared/UninstallInventory.h"
#include "Uninstaller/UninstallSelectionLock.h"

#include <iiUpdateManager/ApplicationLifecycle.h>
#include <iiUpdateManager/MacBundleTrust.h>
#include <QFile>

#import <Foundation/Foundation.h>
#include <cerrno>
#include <fcntl.h>
#include <optional>
#include <sys/stat.h>
#include <unistd.h>

namespace {
namespace fs = std::filesystem;
using namespace iisacc::updates::native;
using namespace society::uninstall;

/// The open descriptor pins the selected root's filesystem identity while
/// signatures, lifecycle state and the Uninstaller cleanup are checked.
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
                 bundle.filename() != std::string("iisacc ") + expectedName + ".app") ||
                !request.userApplications.is_absolute() ||
                (parent != fs::path("/Applications") && parent != request.userApplications &&
                 parent != request.userApplications / "iisacc")) return Result::invalid;
            std::error_code ec;
            if (fs::canonical(parent, ec) != parent || ec) return Result::invalid;
            DirectoryHandle directory{::open(bundle.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC)};
            if (directory.fd < 0 || !sameDirectory(directory.fd, bundle)) return Result::invalid;

            // Direct removal needs a lifecycle gate shared with every running
            // instance. A system or legacy installation without that guarantee
            // fails closed instead of racing an app or requesting elevation.
            if (parent == fs::path("/Applications") || !managedApplicationSupportsGate(bundle)) return Result::unsupported;
            const auto gate = prepare_application_gate(bundle, target.id);
            if (!gate) return Result::invalid;
            auto scheduler = acquire_application_lease({*gate, ApplicationLeaseMode::scheduling});
            if (!scheduler) return Result::running;
            const auto journal = fs::symlink_status(*gate / "transaction", ec);
            if ((!ec && (fs::exists(journal) || fs::is_symlink(journal))) ||
                (ec && ec != std::errc::no_such_file_or_directory)) return Result::recoveryRequired;

            const MacBundleTrust trust{registeredId, request.installedVersion, request.developerTeam};
            const auto trustedAndUnchanged = [&] {
                return sameDirectory(directory.fd, bundle) && managedApplicationSupportsGate(bundle) &&
                    verify_mac_bundle_trust(bundle, trust) == MacBundleTrustResult::Verified &&
                    sameDirectory(directory.fd, bundle);
            };
            const auto preparation = prepareManagedProductRemoval({trustedAndUnchanged, [&] {
                return requestManagedApplicationStop(bundle, registeredId);
            }});
            if (preparation == ManagedProductPreparationResult::invalid) return Result::invalid;
            if (preparation == ManagedProductPreparationResult::running) return Result::running;
            auto maintenance = acquire_application_lease({*gate, ApplicationLeaseMode::maintenance});
            if (!maintenance) return Result::running;

            // Protect the latest selected drive and shared locations under the
            // same lock used by the Uninstaller and drive-selection writer.
            auto selection = lockSharedSelection(QFile::decodeName(request.protection.selectionFile.native().c_str()), 3000);
            if (!selection.ok) return Result::invalid;
            const auto protection = readProtectedSocietyPaths(request.protection, {});
            if (!protection.ok) return Result::invalid;
            auto identity = OwnedIdentity{}.execute(bundle);
            if (!identity.ok || identity.missing || !identity.value.directory || !sameDirectory(directory.fd, bundle))
                return Result::invalid;
            identity.value.purpose = "Verified managed application package";
            const InventorySnapshot snapshot{{identity.value}, protection.paths};

            const ManagedProductRemovalServices services{
                trustedAndUnchanged,
                [&] { return managedApplicationIsRunning(bundle, registeredId).value_or(true); },
                [&] {
                    const auto cleaned = Cleaner({bundle}).execute({snapshot, true, true});
                    // Cleaner can stop after partial recursive cleanup; the UI
                    // must not report a completed uninstall in that case.
                    return cleaned.ok ? ManagedProductCleanupResult::removed : ManagedProductCleanupResult::partial;
                },
                [&] {
                    struct stat remaining{};
                    return ::lstat(bundle.c_str(), &remaining) != 0 && errno == ENOENT;
                }};
            return removeManagedProduct(services);
        }
    } catch (...) { return Result::recoveryRequired; }
}
