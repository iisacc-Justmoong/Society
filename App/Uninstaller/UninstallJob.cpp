#include "UninstallJob.h"
#include "UninstallSelectionLock.h"
#include "Shared/SocietyPathComparison.h"
#include "Shared/UninstallLifecycleGate.h"

#include <QFile>

#include <algorithm>
#include <exception>
#include <fstream>
#include <mutex>
#include <optional>
#include <system_error>

namespace society::uninstall {
namespace {
namespace fs = std::filesystem;

QString qtPath(const fs::path &path) {
#ifdef _WIN32
    return QString::fromStdWString(path.native());
#else
    return QFile::decodeName(path.native().c_str());
#endif
}
UninstallStepResult failure(const std::string &message) { return {false, message}; }

#if !defined(_WIN32)
// Remove only the Builder's known metadata after its app bundles are gone.
// An unknown entry, a changed directory identity, or a newly added file keeps
// the directory intact; remove() can only remove an empty directory.
void cleanProductDirectory(const fs::path &root, UninstallJobResult &result) {
    const auto preserve = [&] { result.unrecorded.push_back(root); };
    if (std::any_of(result.protectedPaths.begin(), result.protectedPaths.end(),
                    [&](const auto &path) { return pathsOverlap(path, root); })) { preserve(); return; }
    const auto before = OwnedIdentity{}.execute(root, true);
    if (!before.ok) { preserve(); return; }
    if (before.missing) return;
    if (!before.value.directory) { preserve(); return; }

    const auto marker = root / ".iisdkbuilder-package";
    const auto icon = root / "Icon\r";
    bool foundMarker = false;
    std::vector<fs::path> metadata;
    std::error_code error;
    fs::directory_iterator item(root, error), end;
    if (error) { preserve(); return; }
    for (; item != end; item.increment(error)) {
        if (error) { preserve(); return; }
        const auto path = item->path();
        if (path != marker && path != icon) { preserve(); return; }
        const auto status = item->symlink_status(error);
        if (error || !fs::is_regular_file(status) || fs::is_symlink(status)) { preserve(); return; }
        if (path == marker) foundMarker = true;
        metadata.push_back(path);
    }
    if (error || !foundMarker) { preserve(); return; }
    std::ifstream file(marker, std::ios::binary);
    std::string content(128, '\0');
    file.read(content.data(), static_cast<std::streamsize>(content.size()));
    content.resize(static_cast<std::size_t>(file.gcount()));
    if (!file.eof() || content != "iiSDKBuilder product package\n") { preserve(); return; }

    InventorySnapshot snapshot;
    snapshot.protectedPaths = result.protectedPaths;
    for (const auto &path : metadata) {
        auto identity = OwnedIdentity{}.execute(path);
        if (!identity.ok || identity.missing || identity.value.directory) { preserve(); return; }
        identity.value.purpose = "Builder product metadata";
        snapshot.owned.push_back(std::move(identity.value));
    }
    const auto cleaned = Cleaner(metadata).execute({snapshot, true, true});
    result.removed.insert(result.removed.end(), cleaned.removed.begin(), cleaned.removed.end());
    if (!cleaned.ok) { preserve(); return; }
    const auto after = OwnedIdentity{}.execute(root, true);
    if (!after.ok || after.missing || !after.value.directory || after.value.device != before.value.device ||
        after.value.inode != before.value.inode) { preserve(); return; }
    error.clear();
    if (!fs::remove(root, error) || error) { preserve(); return; }
    result.removed.push_back(root);
}
#endif
}

UninstallJobResult runUninstallJob(bool confirmed, const UninstallJobInputs &inputs, const UninstallJobPorts &ports) {
    UninstallJobResult result;
    if (!confirmed) { result.sequence.cancelled = true; return result; }
    if (!ports.validateInstallation || !ports.disableServices || !ports.stopProcesses ||
        !ports.verifyServices || !ports.removeApplications) {
        result.sequence.error = "The platform adapter is incomplete."; return result;
    }
    UninstallStepResult checked;
    try { checked = ports.validateInstallation(); }
    catch (const std::exception &error) { result.sequence.failedStep = "validate-installation"; result.sequence.error = error.what(); return result; }
    catch (...) { result.sequence.failedStep = "validate-installation"; result.sequence.error = "The installation could not be validated."; return result; }
    if (!checked.ok) { result.sequence.failedStep = "validate-installation"; result.sequence.error = checked.error; return result; }
    const auto policy = LocationPolicy{}.execute(inputs.runtime.locations);
    if (!policy.ok || !inputs.installation.ok || inputs.lifecycleRoot.isEmpty()) {
        result.sequence.error = policy.ok ? "The uninstall inputs are invalid." : policy.error; return result;
    }
    std::vector<fs::path> allowed;
    for (const auto &candidate : policy.candidates) allowed.push_back(candidate.path);
    std::shared_ptr<GateLease> exclusive;
    std::shared_ptr<SelectionLockResult> selection;
    InventorySnapshot dataSnapshot, packageSnapshot;
    std::mutex mutex;
    UninstallActions actions;
    actions.disableServices = ports.disableServices;
    actions.stopProcesses = ports.stopProcesses;
    actions.acquireExclusiveGate = [&]() -> UninstallStepResult {
        const auto root = nativeInventoryPath(inputs.lifecycleRoot);
        const auto directory = PrivateDirectory{}.execute(root);
        if (!directory.ok) return failure(directory.error);
        auto acquired = LifecycleGate(root / "active.lock").execute(GateMode::Exclusive);
        if (!acquired.ok) return failure(acquired.error);
        exclusive = std::make_shared<GateLease>(std::move(acquired.lease));
        return {true, {}};
    };
    actions.verifyServices = ports.verifyServices;
    actions.lockAndRefreshSelection = [&]() -> UninstallStepResult {
        auto acquired = lockSharedSelection(qtPath(inputs.runtime.selectionFile), 3000);
        if (!acquired.ok) return failure(acquired.error.toStdString());
        selection = std::make_shared<SelectionLockResult>(std::move(acquired));
        const auto protection = readProtectedSocietyPaths(inputs.runtime, {});
        if (!protection.ok) return failure(protection.error);
        result.protectedPaths = protection.paths;
        std::error_code error;
        const auto ledgerStatus = fs::symlink_status(policy.ledger, error);
        if (error == std::errc::no_such_file_or_directory || ledgerStatus.type() == fs::file_type::not_found) {
            dataSnapshot.protectedPaths = protection.paths;
        } else {
            if (error || !fs::is_regular_file(ledgerStatus) || fs::is_symlink(ledgerStatus))
                return failure("The Society inventory is unavailable or redirected.");
            Inventory inventory(policy.ledger, allowed, mutex);
            auto current = inventory.execute({InventoryCommand::Operation::Read, {}, {}});
            if (!current.ok) return failure(current.error);
            for (const auto &path : protection.paths) {
                current = inventory.execute({InventoryCommand::Operation::Protect, path, "Shared data"});
                if (!current.ok) return failure(current.error);
            }
            dataSnapshot = std::move(current.snapshot);
            result.protectedPaths = dataSnapshot.protectedPaths;
        }
        // A protected drive takes precedence over an old broad app-data root.
        // Unknown pre-existing paths are reported instead of inferred as owned.
        for (const auto &candidate : policy.candidates) {
            const bool overlapsProtected = std::any_of(dataSnapshot.protectedPaths.begin(), dataSnapshot.protectedPaths.end(),
                [&](const auto &path) { return pathsOverlap(path, candidate.path); });
            if (overlapsProtected) {
                error.clear();
                const auto status = fs::symlink_status(candidate.path, error);
                if (!error && status.type() != fs::file_type::not_found) result.unrecorded.push_back(candidate.path);
                else if (error && error != std::errc::no_such_file_or_directory) return failure("A protected application location could not be inspected.");
                continue;
            }
            if (std::any_of(dataSnapshot.owned.begin(), dataSnapshot.owned.end(),
                            [&](const auto &entry) { return pathPrefix(entry.path, candidate.path); })) continue;
            error.clear();
            const auto status = fs::symlink_status(candidate.path, error);
            if (!error && status.type() != fs::file_type::not_found) result.unrecorded.push_back(candidate.path);
            else if (error && error != std::errc::no_such_file_or_directory) return failure("An application data candidate could not be inspected.");
        }
        // The ledger is removed last so an earlier failure leaves a retryable
        // record. The Cleaner verifies every root before removing any of them.
        std::stable_partition(dataSnapshot.owned.begin(), dataSnapshot.owned.end(), [&](const auto &entry) {
            return !pathPrefix(entry.path, policy.ledger);
        });
        packageSnapshot.protectedPaths = dataSnapshot.protectedPaths;
        for (const auto &package : inputs.installation.packages) {
            if (std::any_of(packageSnapshot.protectedPaths.begin(), packageSnapshot.protectedPaths.end(),
                            [&](const auto &path) { return pathsOverlap(path, package); }))
                return failure("A Society package overlaps a protected shared drive.");
            // A verified system package manager owns machine-wide package
            // removal and may need elevation. It never receives user paths.
            if (ports.systemManagedPackages) continue;
            auto identity = OwnedIdentity{}.execute(package, true);
            if (!identity.ok) return failure(identity.error);
            if (identity.missing) continue;
            identity.value.purpose = "Society application package";
            packageSnapshot.owned.push_back(std::move(identity.value));
        }
        return {true, {}};
    };
    actions.removeData = [&]() -> UninstallStepResult {
        const auto cleaned = Cleaner(allowed).execute({dataSnapshot, true, true});
        result.removed.insert(result.removed.end(), cleaned.removed.begin(), cleaned.removed.end());
        return {cleaned.ok, cleaned.error};
    };
    actions.removeApplications = [&]() -> UninstallStepResult {
        const auto cleaned = ports.removeApplications(packageSnapshot, inputs.installation.packages);
        if (cleaned.ok && !cleaned.pending) for (const auto &item : packageSnapshot.owned) result.removed.push_back(item.path);
        return cleaned;
    };
    result.sequence = executeUninstall(true, actions);
    if (result.sequence.pending) { result.lifecycleHold = std::move(exclusive); result.selectionHold = std::move(selection); }
#if !defined(_WIN32)
    if (result.sequence.ok) {
        if (!ports.systemManagedPackages) cleanProductDirectory(inputs.installation.productRoot, result);
        const auto root = nativeInventoryPath(inputs.lifecycleRoot);
        bool safe = std::none_of(result.protectedPaths.begin(), result.protectedPaths.end(),
                                 [&](const auto &path) { return pathsOverlap(path, root); });
        std::error_code error;
        fs::directory_iterator item(root, error), end;
        if (error) safe = false;
        for (; safe && item != end; item.increment(error)) {
            if (error || item->path().filename() != "active.lock") safe = false;
        }
        if (error) safe = false;
        auto identity = safe ? OwnedIdentity{}.execute(root, true) : OwnedIdentityResult{};
        if (safe && identity.ok && !identity.missing) {
            identity.value.purpose = "Society lifecycle lock";
            InventorySnapshot finalSnapshot{{identity.value}, result.protectedPaths};
            const auto cleaned = Cleaner({root}).execute({finalSnapshot, true, true});
            if (cleaned.ok) result.removed.insert(result.removed.end(), cleaned.removed.begin(), cleaned.removed.end());
            else safe = false;
        } else if (safe && (!identity.ok || !identity.missing)) safe = false;
        if (!safe) result.unrecorded.push_back(root);
    }
#else
    // Windows Installer may still need the current process to exit. The gate
    // is intentionally retained until the OS has taken over; report the cache.
    if (result.sequence.pending) result.unrecorded.push_back(nativeInventoryPath(inputs.lifecycleRoot));
#endif
    return result;
}

} // namespace society::uninstall
