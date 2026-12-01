#include "UninstallSequence.h"

#include <array>
#include <exception>
#include <string_view>
#include <utility>

namespace society::uninstall {

UninstallSequenceResult executeUninstall(bool confirmed, const UninstallActions &actions) {
    UninstallSequenceResult result;
    if (!confirmed) { result.cancelled = true; return result; }
    using Entry = std::pair<const char *, const std::function<UninstallStepResult()> *>;
    const std::array<Entry, 7> steps{{
        {"disable-services", &actions.disableServices},
        {"stop-processes", &actions.stopProcesses},
        {"exclusive-gate", &actions.acquireExclusiveGate},
        {"verify-services", &actions.verifyServices},
        {"lock-and-refresh-selection", &actions.lockAndRefreshSelection},
        {"remove-data", &actions.removeData},
        {"remove-apps", &actions.removeApplications},
    }};
    for (const auto &[name, action] : steps) {
        if (!*action) { result.failedStep = name; result.error = "The platform adapter is incomplete."; return result; }
    }
    for (const auto &[name, action] : steps) {
        try {
            const auto step = (*action)();
            if (!step.ok) {
                result.failedStep = name;
                result.error = step.error.empty() ? "The uninstall step failed." : step.error;
                return result;
            }
            if (step.pending) {
                if (std::string_view(name) != "remove-apps") {
                    result.failedStep = name; result.error = "A prerequisite cannot remain pending."; return result;
                }
                result.completed.emplace_back(name);
                result.pending = true;
                return result;
            }
            result.completed.emplace_back(name);
        } catch (const std::exception &error) {
            result.failedStep = name; result.error = error.what(); return result;
        } catch (...) {
            result.failedStep = name; result.error = "The uninstall step failed unexpectedly."; return result;
        }
    }
    result.ok = true;
    return result;
}

} // namespace society::uninstall
