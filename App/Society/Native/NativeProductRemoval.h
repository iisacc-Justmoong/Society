#pragma once

#include "ManagedProductRemoval.h"
#include "Society/Updates/ProductUpdateTargets.h"
#include <filesystem>
#include <string>

/// All identities and paths come from the caller's current catalogue and
/// signed configuration. The platform adapter revalidates them before I/O.
struct NativeProductRemovalRequest final {
    ProductUpdateTarget target;
    std::string installedVersion;
    std::string developerTeam;
    std::filesystem::path userApplications;
};

/// Move one trusted, stopped macOS bundle to Trash, preserving documents and
/// other applications. A managed private bundle is locked for the transaction.
/// The caller executes this on a worker and owns the request for its duration.
[[nodiscard]] ManagedProductRemovalResult removeNativeProduct(const NativeProductRemovalRequest &request) noexcept;
