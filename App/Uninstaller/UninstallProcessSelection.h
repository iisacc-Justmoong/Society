#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace society::uninstall {

/// A platform enumerator supplies the executable resolved for one process and
/// whether it belongs to the same user. This record carries no stop authority.
struct ProcessObservation final {
    std::uint64_t pid = 0;
    std::filesystem::path executable;
    bool sameUser = false;
};
struct ProcessSelectionResult final {
    bool ok = false;
    std::string error;
    std::vector<ProcessObservation> processes;
};

/// Select only same-user processes whose entire executable path matches an
/// independently validated installation path. The current process is never
/// selected. A matching process belonging to another user is an error rather
/// than a target. Enumerators must report unresolved matching names as errors.
[[nodiscard]] ProcessSelectionResult selectSocietyProcesses(
    const std::vector<std::filesystem::path> &allowedExecutables,
    const std::vector<ProcessObservation> &observed, std::uint64_t ownPid);

} // namespace society::uninstall
