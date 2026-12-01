#pragma once

#include "UninstallProcessSelection.h"
#include "UninstallSequence.h"

#include <functional>

namespace society::uninstall {

/// The host supplies a fresh observation, a bounded stop attempt, and a wait
/// decision. Callbacks and their captured state remain owned by the caller.
/// A false wait decision ends the operation without deleting any app data.
struct ProcessStopActions final {
    std::function<ProcessSelectionResult()> observe;
    std::function<UninstallStepResult(const ProcessObservation &)> requestStop;
    std::function<bool()> wait;
};

/// Rechecks process identity before requesting shutdown, then waits until all
/// selected processes have actually exited. A service being reaped can exit
/// successfully even when it does not support the cooperative shutdown RPC.
[[nodiscard]] UninstallStepResult stopObservedSocietyProcesses(const ProcessStopActions &);

} // namespace society::uninstall
