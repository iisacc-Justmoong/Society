#include "UninstallProcessStop.h"
#include "Shared/SocietyPathComparison.h"

#include <algorithm>
#include <utility>
#include <vector>

namespace society::uninstall {

UninstallStepResult stopObservedSocietyProcesses(const ProcessStopActions &actions) {
    if (!actions.observe || !actions.requestStop || !actions.wait)
        return {false, "The process shutdown adapter is incomplete."};
    auto active = actions.observe();
    if (!active.ok) return {false, active.error};
    std::vector<std::pair<ProcessObservation, std::string>> failures;
    const auto sameProcess = [](const ProcessObservation &a, const ProcessObservation &b) {
        return a.pid == b.pid && pathPrefix(a.executable, b.executable) && pathPrefix(b.executable, a.executable);
    };
    for (const auto &process : active.processes) {
        // Re-resolve immediately before issuing a stop request to avoid acting
        // on a process selected only by a stale PID snapshot.
        const auto current = actions.observe();
        if (!current.ok) return {false, current.error};
        if (std::none_of(current.processes.begin(), current.processes.end(),
                         [&](const auto &item) { return sameProcess(item, process); })) continue;
        const auto requested = actions.requestStop(process);
        if (!requested.ok) failures.emplace_back(process, requested.error);
    }
    for (;;) {
        active = actions.observe();
        if (!active.ok) return {false, active.error};
        if (active.processes.empty()) return {true, {}};
        if (actions.wait()) continue;
        for (const auto &[process, error] : failures) {
            if (!error.empty() && std::any_of(active.processes.begin(), active.processes.end(),
                                              [&](const auto &item) { return sameProcess(item, process); }))
                return {false, error};
        }
        return {false, "Society is still running. Close it and retry."};
    }
}

} // namespace society::uninstall
