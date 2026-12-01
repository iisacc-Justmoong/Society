#pragma once

#include "SocietyInventoryRecorder.h"

class QString;

namespace society::uninstall {

/// Values are collected at the application boundary, not discovered by the
/// recorder. A nonempty environment drive is protected even when offline.
struct RuntimeInventoryInputs final {
    LocationInputs locations;
    std::filesystem::path selectionFile;
    std::filesystem::path environmentDrive;
    std::vector<std::filesystem::path> additionalProtectedPaths;
};

/// Read-only selection observation. Existing aliases are returned together
/// with their physical locations; failure provides no deletion authority.
struct ProtectionResult final {
    bool ok = false;
    std::string error;
    std::vector<std::filesystem::path> paths;
};

/// Converts an explicitly supplied Qt path to the platform-native filesystem
/// representation; it does not read the environment or access the path.
[[nodiscard]] std::filesystem::path nativeInventoryPath(const QString &);

/// Observe the caller-supplied selection and group roots without creating or
/// changing any path. The caller must hold the shared selection lock when the
/// returned paths are used to authorize deletion.
[[nodiscard]] ProtectionResult readProtectedSocietyPaths(const RuntimeInventoryInputs &,
    const std::filesystem::path &activeDrive);

/// External orchestration reads the supplied selection without opening the
/// drive and then records locations. Malformed selections fail closed. The
/// caller owns the shared per-process mutex for the lifetime of all calls.
[[nodiscard]] RecorderResult recordRuntimeSocietyInventory(const RuntimeInventoryInputs &,
    const std::filesystem::path &activeDrive, std::mutex &processMutex);

} // namespace society::uninstall
