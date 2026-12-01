#pragma once

#include "UninstallInstallation.h"
#include "UninstallSequence.h"

#include <QString>

namespace society::uninstall {

/// Validate package identity before asking the OS to run or stop anything.
/// The paths originate from installationLayout and are never supplied by an
/// inventory file or a remote source.
[[nodiscard]] UninstallStepResult validateSocietyInstallation(const InstallationLayoutResult &);

/// Disable Society-managed automatic services. The desktop product currently
/// registers launch agents only on macOS; other platforms have no such product
/// registration. The caller repeats this while holding the exclusive gate.
[[nodiscard]] UninstallStepResult disableSocietyServices(const InstallationLayoutResult &);

/// Request graceful exit of verified same-user processes and wait for them to
/// disappear. A process that cannot be identified or stopped makes this fail.
[[nodiscard]] UninstallStepResult stopSocietyProcesses(const InstallationLayoutResult &, const QString &lifecycleRoot);

/// Platform fallback for an older process without the cooperative channel.
/// `isMainApp` must never be force-killed; false identifies a background helper.
[[nodiscard]] UninstallStepResult stopLegacySocietyProcess(std::uint64_t pid, bool isMainApp);

} // namespace society::uninstall
