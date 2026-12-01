#pragma once

#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

namespace society::uninstall {

/// A file identity captured before a deletion request. The path and purpose
/// are descriptive; deletion additionally requires the current object to have
/// the same device, inode and kind under an independently supplied policy.
struct OwnedPath final {
    std::filesystem::path path;
    std::string purpose;
    std::uint64_t device = 0;
    std::uint64_t inode = 0;
    bool directory = false;
};

/// A point-in-time inventory. Protected paths are never deletion targets or
/// descendants of a deletion target, including when supplied by another app.
struct InventorySnapshot final {
    std::vector<OwnedPath> owned;
    std::vector<std::filesystem::path> protectedPaths;
};

/// One explicit inventory operation; caller-provided paths carry no implicit
/// authority and are checked against the independently supplied allowlist.
struct InventoryCommand final {
    enum class Operation { Read, RememberOwned, Protect };
    Operation operation;
    std::filesystem::path path;
    std::string purpose;
};

/// An operation either returns a validated snapshot or an error. The snapshot
/// belongs to the caller and is stale as soon as another writer updates it.
struct InventoryResult final {
    bool ok = false;
    std::string error;
    InventorySnapshot snapshot;
};

/// Distinguishes a successfully created final component from an already
/// existing directory; `created` is meaningful only when `ok` is true.
struct DirectoryResult final {
    bool ok = false;
    bool created = false;
    std::string error;
};

/// Prepares an explicitly supplied private directory without traversing a
/// symbolic link. The caller chooses and owns the path; on failure no ledger
/// is opened and the error describes why the path cannot be trusted. `created`
/// is true only when this invocation created the exact final component.
class PrivateDirectory final {
public:
    [[nodiscard]] DirectoryResult execute(const std::filesystem::path &) const;
};

/// The inspected identity is usable only with an independently validated
/// allowlist and protected-path snapshot. Missing is distinct from failure.
struct OwnedIdentityResult final {
    bool ok = false;
    bool missing = false;
    std::string error;
    OwnedPath value;
};

/// Reads one explicitly supplied path without following any parent or leaf
/// link. This observer never writes, grants ownership, or removes the target.
class OwnedIdentity final {
public:
    [[nodiscard]] OwnedIdentityResult execute(const std::filesystem::path &, bool missingOkay = false) const;
};

/// Maintains an identity-bound, bounded inventory at a caller-owned location.
/// execute serializes writers across processes and commits a complete record
/// atomically. Its owner supplies a shared in-process mutex and must keep it
/// alive, and supplies an exact set of permitted Society-owned paths. It does
/// not create a target or delete any user data.
class Inventory final {
public:
    Inventory(std::filesystem::path ledger, std::vector<std::filesystem::path> allowed, std::mutex &processMutex);
    [[nodiscard]] InventoryResult execute(const InventoryCommand &) const;
private:
    std::filesystem::path ledger_;
    std::vector<std::filesystem::path> allowed_;
    std::mutex &processMutex_;
};

/// A reviewed snapshot and explicit lifecycle/confirmation decisions. These
/// flags are supplied by the outer application; the cleaner never infers them.
struct CleanupRequest final {
    InventorySnapshot snapshot;
    bool confirmed = false;
    bool quiesced = false;
};

/// Successful paths are reported even if a later path fails. A failed result
/// therefore must be presented as partial, and can be retried after inspection.
struct CleanupResult final {
    bool ok = false;
    std::string error;
    std::vector<std::filesystem::path> removed;
};

/// Removes only exact allowed entries whose recorded identity still matches.
/// It rejects unconfirmed or non-quiesced requests and protected overlap. It
/// does not follow symlinks and rejects mount boundaries during recursion,
/// including same-device bind mounts when the platform exposes mount identity.
/// It fails closed when that identity cannot be checked. The caller must
/// establish quiescence; that property cannot be inferred from the request flag.
/// A failure can leave a partially removed owned tree and reports it for retry.
class Cleaner final {
public:
    explicit Cleaner(std::vector<std::filesystem::path> allowed);
    [[nodiscard]] CleanupResult execute(const CleanupRequest &) const;
private:
    std::vector<std::filesystem::path> allowed_;
};

} // namespace society::uninstall
