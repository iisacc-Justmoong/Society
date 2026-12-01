#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace society::uninstall {

/// Desktop conventions are selected by the caller; the policy itself does not
/// read environment variables, discover the current user or access the disk.
enum class DesktopPlatform { MacOS, Windows, Linux };
/// Absolute platform locations are supplied by the application boundary.
/// They are data, not permission to delete the directories they identify.
struct LocationInputs final {
    DesktopPlatform platform;
    std::filesystem::path home;
    std::filesystem::path appData;
    std::filesystem::path appCache;
    std::filesystem::path genericCache;
    std::filesystem::path genericConfig;
};

/// Candidates describe exact Society-specific namespaces, not proof that a
/// file was created by Society. Existing paths are recorded separately with
/// their filesystem identity before they can become deletion targets.
struct OwnedCandidate final {
    std::filesystem::path path;
    std::string purpose;
};
/// The ledger and candidates are meaningful only when `ok` is true. The
/// protected paths are shared metadata, independent of candidate existence.
struct LocationResult final {
    bool ok = false;
    std::string error;
    std::filesystem::path ledger;
    std::vector<OwnedCandidate> candidates;
    std::vector<std::filesystem::path> protectedPaths;
};

/// Maps injected OS locations to Society-specific candidates. It never scans,
/// creates or deletes a path and explicitly protects the shared drive setting.
class LocationPolicy final {
public:
    [[nodiscard]] LocationResult execute(const LocationInputs &) const;
};

/// Derive shared group locations from caller-supplied platform data roots.
/// A custom group root is protected as a whole because other applications may
/// place personal data anywhere beneath it. This function performs no I/O.
[[nodiscard]] std::vector<std::filesystem::path> sharedGroupProtection(DesktopPlatform,
    const std::filesystem::path &home, const std::filesystem::path &genericData,
    const std::filesystem::path &configuredRoot);

} // namespace society::uninstall
