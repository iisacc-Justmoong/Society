#pragma once

#include "UninstallProcessSelection.h"

namespace society::uninstall {

/// A read-only process snapshot. If a potentially matching process cannot be
/// identified, the operation fails instead of guessing which process to stop.
struct ProcessSnapshotResult final {
    bool ok = false;
    std::string error;
    std::vector<ProcessObservation> processes;
};

/// Enumerate processes belonging to the caller and resolve only executable
/// names present in the supplied validated installation paths. No signal or
/// shutdown request is sent by this operation.
[[nodiscard]] ProcessSnapshotResult observeSocietyProcesses(
    const std::vector<std::filesystem::path> &allowedExecutables);

} // namespace society::uninstall
