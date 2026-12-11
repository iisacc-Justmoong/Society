#pragma once

#include <filesystem>
#include <functional>
#include <optional>

/// Results distinguish a completed Trash move from a refused or uncertain
/// operation. Recovery means the original location could not be restored.
enum class ManagedProductRemovalResult { removed, invalid, running, failed, recoveryRequired };

/// Describes one ordinary Trash attempt without granting extra authority.
/// A permission refusal is distinct from all other failures so only that case
/// can request the user's operating-system authorization. A moved result owns
/// the returned destination until the caller verifies its identity.
struct ManagedProductTrashAttempt final {
    enum class Status { moved, permissionDenied, failed };
    Status status = Status::failed;
    std::filesystem::path destination;
};

/// Capabilities are supplied by the platform boundary for one exact, already
/// selected application. They borrow no user document or product data paths.
/// The caller serializes access and retains any lifecycle lease until return.
struct ManagedProductRemovalServices final {
    std::function<bool()> trustedAndUnchanged;
    std::function<bool()> running;
    std::function<ManagedProductTrashAttempt()> moveToTrash;
    std::function<std::optional<std::filesystem::path>()> moveToTrashWithAuthorization;
    std::function<bool(const std::filesystem::path &)> movedIdentityMatches;
    std::function<bool(const std::filesystem::path &)> restore;
};

/// Verify, move and recheck a selected bundle. If a process appears or the
/// moved identity is uncertain, attempt a no-overwrite restoration. No
/// installer, app process or personal data directory is touched. Permission
/// fallback rechecks trust and process state before invoking the supplied
/// authorization capability; cancellation remains a failure.
[[nodiscard]] ManagedProductRemovalResult removeManagedProduct(const ManagedProductRemovalServices &services);
