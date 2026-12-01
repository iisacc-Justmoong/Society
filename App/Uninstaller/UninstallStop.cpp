#include "UninstallPlatform.h"
#include "UninstallProcessPlatform.h"
#include "UninstallProcessStop.h"
#include "Shared/SocietyPathComparison.h"
#include "Shared/SocietyShutdownChannel.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QThread>

#include <utility>

namespace society::uninstall {

UninstallStepResult stopSocietyProcesses(const InstallationLayoutResult &layout, const QString &root) {
    if (!layout.ok) return {false, "The Society installation layout is invalid."};
    const auto currentPid = static_cast<std::uint64_t>(QCoreApplication::applicationPid());
    auto observe = [&]() -> ProcessSelectionResult {
        auto snapshot = observeSocietyProcesses(layout.processExecutables);
        if (!snapshot.ok) return {false, std::move(snapshot.error), {}};
        return selectSocietyProcesses(layout.processExecutables, snapshot.processes, currentPid);
    };
    const auto request = [&](const ProcessObservation &process) -> UninstallStepResult {
        const auto shutdown = requestSocietyShutdown(root, process.pid);
        if (!shutdown.ok) {
            const bool mainApp = pathPrefix(process.executable, layout.societyExecutable) &&
                                 pathPrefix(layout.societyExecutable, process.executable);
            return stopLegacySocietyProcess(process.pid, mainApp);
        }
        return {true, {}};
    };
    QElapsedTimer deadline;
    const auto wait = [&] {
        if (!deadline.isValid()) deadline.start();
        if (deadline.elapsed() >= 20000) return false;
        QThread::msleep(100);
        return true;
    };
    return stopObservedSocietyProcesses({observe, request, wait});
}

} // namespace society::uninstall
