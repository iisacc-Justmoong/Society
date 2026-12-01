#pragma once

#include "UninstallInstallation.h"
#include "UninstallSelectionLock.h"
#include "UninstallSequence.h"
#include "Shared/SocietyInventoryRuntime.h"
#include "Shared/UninstallLifecycleGate.h"

#include <QString>

namespace society::uninstall {

/// All locations are supplied by the outer application. The job never derives
/// deletion authority from the inventory without an independent path policy.
struct UninstallJobInputs final {
    RuntimeInventoryInputs runtime;
    InstallationLayoutResult installation;
    QString lifecycleRoot;
};

/// Platform operations are injected so ordering and file effects can be tested
/// against isolated fixtures without launching apps or touching real services.
struct UninstallJobPorts final {
    std::function<UninstallStepResult()> validateInstallation;
    std::function<UninstallStepResult()> disableServices;
    std::function<UninstallStepResult()> stopProcesses;
    std::function<UninstallStepResult()> verifyServices;
    std::function<UninstallStepResult(const InventorySnapshot &, const std::vector<std::filesystem::path> &)> removeApplications;
    bool systemManagedPackages = false;
};

/// The result preserves both partial work and paths whose ownership could not
/// be established. A successful sequence with unrecorded paths is incomplete.
struct UninstallJobResult final {
    UninstallSequenceResult sequence;
    std::vector<std::filesystem::path> removed;
    std::vector<std::filesystem::path> unrecorded;
    std::vector<std::filesystem::path> protectedPaths;
    /// Pending OS handoffs retain both locks until this result is released.
    std::shared_ptr<GateLease> lifecycleHold;
    std::shared_ptr<SelectionLockResult> selectionHold;
};

/// External orchestration holds the exclusive lifecycle lease and the shared
/// selection lock while it refreshes protection, verifies identities and
/// removes recorded data. It never opens the user's shared drive for writing.
[[nodiscard]] UninstallJobResult runUninstallJob(bool confirmed, const UninstallJobInputs &, const UninstallJobPorts &);

} // namespace society::uninstall
