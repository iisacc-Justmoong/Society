#include "ManagedWorkerLoop.h"

ManagedWorkerLoopResult runManagedWorkerLoop(
    long waitForPid, unsigned attempts, const ManagedWorkerLoopServices &services) noexcept {
    using iisacc::updates::native::ApplicationUpdateOutcome;
    if (waitForPid < 0 || waitForPid == 1 || !services.requestProductStop || !services.processRunning ||
        !services.runUpdate || !services.pause || !services.relaunchApplication) return ManagedWorkerLoopResult::invalid_services;
    try {
        bool stopRequested = false;
        for (unsigned attempt = 0; attempt < attempts; ++attempt) {
            if (!stopRequested) stopRequested = services.requestProductStop();
            if (stopRequested) {
                if (waitForPid > 1) {
                    const auto running = services.processRunning(waitForPid);
                    if (!running) return ManagedWorkerLoopResult::process_error;
                    if (!*running) waitForPid = 0;
                }
                if (waitForPid == 0) {
                    const auto result = services.runUpdate();
                    if (result == ApplicationUpdateOutcome::no_job) return ManagedWorkerLoopResult::no_job;
                    if (result == ApplicationUpdateOutcome::applied || result == ApplicationUpdateOutcome::rolled_back) {
                        if (!services.relaunchApplication(result)) return ManagedWorkerLoopResult::relaunch_failed;
                        if (result == ApplicationUpdateOutcome::rolled_back) return ManagedWorkerLoopResult::update_failed;
                        return ManagedWorkerLoopResult::completed;
                    }
                    if (result != ApplicationUpdateOutcome::busy && result != ApplicationUpdateOutcome::waiting_for_exit)
                        return ManagedWorkerLoopResult::update_failed;
                }
            }
            if (attempt + 1 < attempts) services.pause();
        }
        return stopRequested ? ManagedWorkerLoopResult::wait_timeout : ManagedWorkerLoopResult::stop_timeout;
    } catch (...) {
        return ManagedWorkerLoopResult::callback_error;
    }
}
