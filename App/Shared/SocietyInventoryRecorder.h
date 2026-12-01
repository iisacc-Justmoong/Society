#pragma once

#include "SocietyOwnedLocations.h"
#include "UninstallInventory.h"

namespace society::uninstall {

/// The caller supplies operating-system paths and every known shared drive.
/// A protected drive is registered before any candidate can be recorded.
struct RecorderCommand final {
    LocationInputs locations;
    std::vector<std::filesystem::path> protectedPaths;
    /// Exact allowlisted paths whose creation the calling boundary has just
    /// verified. A name, existence or prior installation is not proof; the
    /// caller must prevent replacement before the inventory captures identity.
    std::vector<std::filesystem::path> createdPaths;
};
/// Unrecorded candidates remain outside the inventory and must be reported as
/// incomplete. On failure the returned snapshot is not deletion authority.
struct RecorderResult final {
    bool ok = false;
    std::string error;
    InventorySnapshot snapshot;
    std::vector<std::filesystem::path> unrecorded;
};

/// External orchestration for preparing the private ledger and recording
/// existing candidates. The caller owns the mutex and shares it across all
/// in-process users of that ledger. This function never removes app data.
[[nodiscard]] RecorderResult recordSocietyInventory(const RecorderCommand &, std::mutex &processMutex);

} // namespace society::uninstall
