#pragma once

#include "ManagedProductRemoval.h"
#include "Society/Updates/ProductUpdateTargets.h"
#include "Shared/SocietyInventoryRuntime.h"
#include <filesystem>
#include <string>

/// All identities and paths come from the caller's current catalogue and
/// signed configuration. The platform adapter revalidates them before I/O.
struct NativeProductRemovalRequest final {
    ProductUpdateTarget target;
    std::string installedVersion;
    std::string developerTeam;
    std::filesystem::path userApplications;
    society::uninstall::RuntimeInventoryInputs protection;
};

/// Request a normal quit and uninstall one trusted, stopped macOS bundle using
/// the shared Uninstaller cleaner. The caller supplies protected user paths;
/// a private managed bundle is locked for the transaction. Partial cleanup is
/// reported for recovery; personal documents and settings are not targeted.
/// The caller executes this on a worker and owns the request for its duration.
[[nodiscard]] ManagedProductRemovalResult removeNativeProduct(const NativeProductRemovalRequest &request) noexcept;
