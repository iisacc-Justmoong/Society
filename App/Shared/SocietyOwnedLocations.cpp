#include "SocietyOwnedLocations.h"
#include "SocietyPathComparison.h"

#include <algorithm>

namespace society::uninstall {
namespace {
namespace fs = std::filesystem;

bool validRoot(const fs::path &path) {
    return path.is_absolute() && path != path.root_path() && path.lexically_normal() == path &&
        path.native().find(typename fs::path::value_type{}) == fs::path::string_type::npos;
}
}

LocationResult LocationPolicy::execute(const LocationInputs &input) const {
    LocationResult result;
    for (const auto &path : {input.home, input.appData, input.appCache, input.genericCache, input.genericConfig}) {
        if (!validRoot(path)) { result.error = "A platform data location is invalid."; return result; }
    }
    // Never infer ownership of a broad home, configuration or cache root.
    for (const auto &path : {input.appData, input.appCache}) {
        if (pathPrefix(path, input.home) || pathPrefix(path, input.genericCache) || pathPrefix(path, input.genericConfig)) {
            result.error = "An application data location is broader than its Society namespace."; return result;
        }
    }
    result.ledger = input.appData / "Uninstall" / "inventory.json";
    const auto add = [&](fs::path path, std::string purpose) {
        if (!validRoot(path) || path == input.home || path == input.genericCache || path == input.genericConfig) return;
        if (std::none_of(result.candidates.begin(), result.candidates.end(),
                         [&](const auto &item) { return item.path == path; }))
            result.candidates.push_back({std::move(path), std::move(purpose)});
    };
    add(input.appData, "Society application data");
    add(input.appCache, "Society application cache");
    add(input.genericCache / "iisacc" / "updates" / "society", "Society update cache");
    add(input.genericConfig / "iisacc" / "Society" / "agent-runtime.json", "Society agent settings");
    add(input.home / ".iisacc-society-ipc-v1", "Society local service endpoints");
    if (input.platform == DesktopPlatform::MacOS) {
        const auto containers = input.home / "Library" / "Containers";
        add(containers / "com.iisacc.society", "Society application container");
        add(containers / "com.iisacc.society.daemon", "Society daemon container");
        add(containers / "com.iisacc.society.uninstaller", "Society uninstaller container");
        add(input.home / "Library" / "Saved Application State" / "com.iisacc.society.savedState", "Society window state");
    }
    // Other iisacc apps use this selection to find the user's Society drive.
    // The directory around it can contain Society-only settings, so protect the
    // exact shared file rather than treating the entire parent as disposable.
    result.protectedPaths.push_back(input.genericConfig / "iisacc" / "Society" / "storage.json");
    result.ok = true;
    return result;
}

std::vector<fs::path> sharedGroupProtection(DesktopPlatform platform, const fs::path &home,
                                            const fs::path &genericData, const fs::path &configuredRoot) {
    if (!configuredRoot.empty()) return {configuredRoot};
    if (platform == DesktopPlatform::MacOS) return {home / "Library" / "Group Containers"};
    const auto group = genericData / "iisacc" / "Society";
    return {group / "Society.societycontainer", group / "Logical Disks",
        group / "Library" / "Application Support" / "iisacc" / "Society" / "storage.json",
        group / ".iisacc-storage.lock", group / ".iisacc-storage.guard"};
}
} // namespace society::uninstall
