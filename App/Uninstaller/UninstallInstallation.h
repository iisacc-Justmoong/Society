#pragma once

#include "Shared/SocietyOwnedLocations.h"

namespace society::uninstall {

/// Paths derived from this uninstaller's product layout. They are candidates,
/// not ownership proof; the platform adapter must validate the installed
/// package markers or signatures before using them for process or file work.
struct InstallationLayoutResult final {
    bool ok = false;
    std::string error;
    std::filesystem::path productRoot;
    std::filesystem::path selfPackage;
    std::filesystem::path societyExecutable;
    std::vector<std::filesystem::path> processExecutables;
    std::vector<std::filesystem::path> packages;
};

/// Derives only the iiSDKBuilder product layout for an explicit executable
/// path. No path is opened or removed and no environment value is read.
[[nodiscard]] InstallationLayoutResult installationLayout(DesktopPlatform, const std::filesystem::path &selfExecutable);

} // namespace society::uninstall
