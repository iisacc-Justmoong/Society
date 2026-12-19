#pragma once

#include <functional>

/// An incomplete uninstall is never reported as successful. Recovery means
/// that an irreversible cleanup may have stopped after removing some files.
enum class ManagedProductRemovalResult { removed, invalid, running, unsupported, failed, recoveryRequired };

/// Preparation never removes an app. The supplied trust check protects the quit
/// request, and the stop capability must return only after observed process exit.
enum class ManagedProductPreparationResult { ready, invalid, running };
struct ManagedProductPreparationServices final {
    std::function<bool()> trustedAndUnchanged;
    std::function<bool()> requestStopAndWait;
};

/// Verify before and after a normal quit request; a refused or unconfirmed quit
/// leaves the application installed. The caller retains its scheduling lease.
[[nodiscard]] ManagedProductPreparationResult prepareManagedProductRemoval(
    const ManagedProductPreparationServices &services);

/// A cleanup may fail before touching the tree or after a partial removal.
enum class ManagedProductCleanupResult { removed, failed, partial };

/// Capabilities are supplied by the platform boundary for one exact, already
/// selected application. They borrow no user document or product data paths.
/// The caller serializes access and retains any lifecycle lease until return.
struct ManagedProductRemovalServices final {
    std::function<bool()> trustedAndUnchanged;
    std::function<bool()> running;
    std::function<ManagedProductCleanupResult()> removeOwnedFiles;
    std::function<bool()> selectedPathAbsent;
};

/// Verify the selected stopped bundle, invoke the supplied Uninstaller cleanup,
/// and report success only after the selected path is observed absent. A
/// partial or uncertain cleanup requires attention; it is never called success.
[[nodiscard]] ManagedProductRemovalResult removeManagedProduct(const ManagedProductRemovalServices &services);
