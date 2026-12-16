#pragma once

#include "UninstallInventory.h"

#if defined(_WIN32)
namespace society::uninstall::windows {

/// All operations take explicit paths and reject reparse points in ancestors.
/// They are called only while the caller holds the relevant inventory or
/// lifecycle lease. Results never grant authority for an arbitrary path.
struct ReadResult final {
    bool ok = false;
    bool missing = false;
    std::string bytes;
    std::string error;
};
struct IdentityResult final {
    bool ok = false;
    bool missing = false;
    OwnedPath value;
    std::string error;
};

/// A private object is owned by the current user and grants no write/delete
/// access to untrusted principals. System and built-in administrators remain
/// valid operating-system owners of access rights.
[[nodiscard]] bool isPrivateOwnedHandle(void *handle);
/// Give a real, caller-owned directory a protected DACL for the user, SYSTEM
/// and Administrators only. Reparse points and other owners are rejected.
[[nodiscard]] bool protectPrivateDirectory(const std::filesystem::path &);
[[nodiscard]] DirectoryResult prepareDirectory(const std::filesystem::path &);
[[nodiscard]] ReadResult readPrivateFile(const std::filesystem::path &, std::size_t limit);
[[nodiscard]] bool replacePrivateFile(const std::filesystem::path &, const std::string &, std::string &error);
[[nodiscard]] IdentityResult identify(const std::filesystem::path &, bool missingOkay);
[[nodiscard]] bool removeVerified(const OwnedPath &, std::string &error);
/// Inspect an installed product tree without modifying it. Any reparse point,
/// mount boundary, inaccessible entry or excessive depth causes failure.
[[nodiscard]] bool verifyInstalledTree(const std::filesystem::path &, std::string &error);

} // namespace society::uninstall::windows
#endif
