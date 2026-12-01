#include "SocietyInventoryRecorder.h"
#include "SocietyPathComparison.h"

#include <algorithm>
#include <system_error>

namespace society::uninstall {
namespace {
namespace fs = std::filesystem;
}

RecorderResult recordSocietyInventory(const RecorderCommand &command, std::mutex &processMutex) {
    RecorderResult result;
    const auto layout = LocationPolicy{}.execute(command.locations);
    if (!layout.ok) { result.error = layout.error; return result; }
    auto protectedPaths = layout.protectedPaths;
    protectedPaths.insert(protectedPaths.end(), command.protectedPaths.begin(), command.protectedPaths.end());
    for (const auto &path : protectedPaths) {
        if (pathsOverlap(path, layout.ledger.parent_path())) {
            result.error = "The private inventory location overlaps protected data."; return result;
        }
    }
    const auto dataDirectory = PrivateDirectory{}.execute(command.locations.appData);
    if (!dataDirectory.ok) { result.error = dataDirectory.error; return result; }
    const auto ledgerDirectory = PrivateDirectory{}.execute(layout.ledger.parent_path());
    if (!ledgerDirectory.ok) { result.error = ledgerDirectory.error; return result; }
    const bool cacheProtected = std::any_of(protectedPaths.begin(), protectedPaths.end(),
        [&](const auto &path) { return pathsOverlap(path, command.locations.appCache); });
    bool cacheCreated = false;
    if (!cacheProtected) {
        const auto cacheDirectory = PrivateDirectory{}.execute(command.locations.appCache);
        if (!cacheDirectory.ok) { result.error = cacheDirectory.error; return result; }
        cacheCreated = cacheDirectory.created;
    }
    std::vector<fs::path> allowed;
    for (const auto &candidate : layout.candidates) allowed.push_back(candidate.path);
    Inventory inventory(layout.ledger, allowed, processMutex);
    auto state = inventory.execute({InventoryCommand::Operation::Read, {}, {}});
    if (!state.ok) { result.error = state.error; return result; }
    for (const auto &path : protectedPaths) {
        state = inventory.execute({InventoryCommand::Operation::Protect, path, "Shared data"});
        if (!state.ok) { result.error = state.error; return result; }
    }
    for (const auto &candidate : layout.candidates) {
        if (std::any_of(state.snapshot.protectedPaths.begin(), state.snapshot.protectedPaths.end(),
                        [&](const auto &path) { return pathsOverlap(path, candidate.path); })) {
            result.unrecorded.push_back(candidate.path);
            continue;
        }
        const auto overlap = std::find_if(state.snapshot.owned.begin(), state.snapshot.owned.end(),
            [&](const auto &entry) { return entry.path != candidate.path && pathsOverlap(entry.path, candidate.path); });
        if (overlap != state.snapshot.owned.end()) continue;
        std::error_code error;
        const auto status = fs::symlink_status(candidate.path, error);
        if (error == std::errc::no_such_file_or_directory || status.type() == fs::file_type::not_found) continue;
        if (error || fs::is_symlink(status) || (!fs::is_directory(status) && !fs::is_regular_file(status))) {
            result.unrecorded.push_back(candidate.path);
            continue;
        }
        const auto known = std::find_if(state.snapshot.owned.begin(), state.snapshot.owned.end(),
            [&](const auto &entry) { return entry.path == candidate.path; });
        const bool justCreated = (candidate.path == command.locations.appData && dataDirectory.created) ||
            (candidate.path == command.locations.appCache && cacheCreated) ||
            std::find(command.createdPaths.begin(), command.createdPaths.end(), candidate.path) != command.createdPaths.end();
        if (known == state.snapshot.owned.end() && !justCreated) {
            result.unrecorded.push_back(candidate.path);
            continue;
        }
        state = inventory.execute({InventoryCommand::Operation::RememberOwned, candidate.path, candidate.purpose});
        if (!state.ok) { result.error = state.error; return result; }
    }
    result.snapshot = std::move(state.snapshot);
    result.ok = true;
    return result;
}
} // namespace society::uninstall
