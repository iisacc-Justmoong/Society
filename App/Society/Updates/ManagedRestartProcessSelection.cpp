#include "ManagedRestartProcessSelection.h"

#include <algorithm>

std::optional<std::vector<long>> selectManagedRestartProcesses(
    const std::filesystem::path &target, const std::vector<ManagedRestartProcess> &observed,
    long workerPid) noexcept {
    try {
        if (!target.is_absolute() || target.lexically_normal() != target || target.extension() != ".app" || workerPid <= 1)
            return std::nullopt;
        std::vector<long> result;
        for (const auto &process : observed) {
            if (process.pid <= 1 || !process.bundle.is_absolute() ||
                process.bundle.lexically_normal() != process.bundle) return std::nullopt;
            if (process.bundle != target) continue;
            if (process.pid == workerPid || !process.sameUser.value_or(false)) return std::nullopt;
            if (std::find(result.begin(), result.end(), process.pid) == result.end()) result.push_back(process.pid);
        }
        return result;
    } catch (...) { return std::nullopt; }
}
