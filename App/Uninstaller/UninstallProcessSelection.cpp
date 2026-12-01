#include "UninstallProcessSelection.h"
#include "Shared/SocietyPathComparison.h"

#include <algorithm>

namespace society::uninstall {

ProcessSelectionResult selectSocietyProcesses(const std::vector<std::filesystem::path> &allowed,
                                               const std::vector<ProcessObservation> &observed,
                                               std::uint64_t ownPid) {
    ProcessSelectionResult result;
    if (allowed.empty() || ownPid == 0 || std::any_of(allowed.begin(), allowed.end(), [](const auto &path) {
            return !path.is_absolute() || path == path.root_path() || path.lexically_normal() != path ||
                path.native().find(std::filesystem::path::value_type{}) != std::filesystem::path::string_type::npos;
        })) {
        result.error = "The installed process paths are invalid."; return result;
    }
    for (const auto &process : observed) {
        if (process.pid <= 1 || process.pid == ownPid ||
            !process.executable.is_absolute() || process.executable.lexically_normal() != process.executable) continue;
        const auto match = std::find_if(allowed.begin(), allowed.end(), [&](const auto &path) {
            return pathPrefix(path, process.executable) && pathPrefix(process.executable, path);
        });
        if (match != allowed.end()) {
            if (!process.sameUser) { result.error = "Another user is running this Society installation."; return result; }
            result.processes.push_back(process);
        }
    }
    result.ok = true;
    return result;
}

} // namespace society::uninstall
