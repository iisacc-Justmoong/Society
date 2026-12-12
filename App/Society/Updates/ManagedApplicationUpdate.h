#pragma once

#include <iiUpdateManager/ApplicationLifecycle.h>
#include <iiUpdateManager/ApplicationUpdate.h>
#include <iiUpdateManager/NativeUpdateManager.h>
#include <filesystem>
#include <functional>
#include <string>

/// One previously authenticated app-tree delta and its installed target. The
/// caller owns the prepared tree and supplies trusted product/team identities.
struct ManagedApplicationUpdateRequest final {
    iisacc::updates::native::PreparedApplication prepared;
    std::filesystem::path installed;
    std::string bundleIdentifier, developerTeam;
    iisacc::updates::native::ApplicationUpdateUnit unit =
        iisacc::updates::native::ApplicationUpdateUnit::application_bundle;
    // Optional absent sibling destination for a verified bundle name migration.
    // The update worker owns no caller data and never overwrites this path.
    std::filesystem::path finalInstalled;
};

/// The injected verifier authenticates both trees; the launcher starts an
/// independent Society worker and reports only whether it was started.
struct ManagedApplicationUpdateServices final {
    iisacc::updates::native::ApplicationUpdateCallbacks callbacks;
    std::function<bool(const std::filesystem::path &)> launchWorker;
    std::function<bool()> workerAvailable;
};

enum class ManagedApplicationUpdateResult { scheduled, busy, rejected, recoveryRequired, unsupported };

/// Copy the prepared tree beside the installed app, persist an identity-bound
/// job and start the independent worker. A scheduled result does not mean the
/// app has been updated. If worker launch or journal durability is uncertain,
/// the staged tree and journal are retained for recovery. This function never
/// runs an installer, changes the installed app or waits for a running app.
[[nodiscard]] ManagedApplicationUpdateResult scheduleManagedApplicationUpdate(
    const ManagedApplicationUpdateRequest &, const ManagedApplicationUpdateServices &) noexcept;
