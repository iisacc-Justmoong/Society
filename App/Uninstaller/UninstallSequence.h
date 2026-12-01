#pragma once

#include <functional>
#include <string>
#include <vector>

namespace society::uninstall {

/// Each adapter returns a truthful result; an error may follow partial work
/// within that step. Callers retain any acquired lease until the sequence ends.
struct UninstallStepResult final {
    bool ok = false;
    std::string error;
    bool pending = false;
};

/// Explicitly injected platform actions. The sequence does not own system
/// resources; the caller owns the captured gate and selection-lock lifetimes.
struct UninstallActions final {
    std::function<UninstallStepResult()> disableServices;
    std::function<UninstallStepResult()> stopProcesses;
    std::function<UninstallStepResult()> acquireExclusiveGate;
    std::function<UninstallStepResult()> verifyServices;
    std::function<UninstallStepResult()> lockAndRefreshSelection;
    std::function<UninstallStepResult()> removeData;
    std::function<UninstallStepResult()> removeApplications;
};

/// Completed steps are retained after failure so the caller can report a
/// partial uninstall. Cancellation before confirmation never starts an action.
struct UninstallSequenceResult final {
    bool ok = false;
    bool cancelled = false;
    bool pending = false;
    std::string failedStep;
    std::string error;
    std::vector<std::string> completed;
};

/// External orchestration enforces ordering and stops on the first error. It
/// first validates the complete adapter, and never treats an exception as a
/// successful uninstall. All side effects belong to the injected actions.
[[nodiscard]] UninstallSequenceResult executeUninstall(bool confirmed, const UninstallActions &);

} // namespace society::uninstall
