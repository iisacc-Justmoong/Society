#pragma once

#include <filesystem>
#include <optional>
#include <vector>

/// One OS-observed application with the requested bundle identifier. The
/// caller owns the snapshot and supplies a resolved bundle path and owner;
/// an unknown identity cannot authorize a stop request.
struct ManagedRestartProcess final {
    long pid = 0;
    std::filesystem::path bundle;
    std::optional<bool> sameUser;
};

/// Select only processes in the exact target bundle. Other installations are
/// ignored; ambiguous paths, the worker itself and a different or unknown
/// owner at the target fail closed. The function has no external effects.
[[nodiscard]] std::optional<std::vector<long>> selectManagedRestartProcesses(
    const std::filesystem::path &target, const std::vector<ManagedRestartProcess> &observed,
    long workerPid) noexcept;
