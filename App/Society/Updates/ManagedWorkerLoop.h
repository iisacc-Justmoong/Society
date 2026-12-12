#pragma once

#include <iiUpdateManager/ApplicationUpdate.h>
#include <functional>
#include <optional>

/// Distinguish a completed transaction from bounded waits and failures; the
/// caller retains ownership of the durable journal on every failure.
enum class ManagedWorkerLoopResult {
    completed, no_job, relaunch_failed, stop_timeout, wait_timeout, process_error, update_failed, invalid_services, callback_error
};

/// Borrowed synchronous ports for one worker run. The provider controls the
/// process and journal resources and must keep the callbacks alive throughout
/// the call. A missing process observation means the caller cannot establish
/// that the product has exited, and therefore cannot authorize replacement.
struct ManagedWorkerLoopServices {
    std::function<bool()> requestProductStop;
    std::function<std::optional<bool>(long)> processRunning;
    std::function<iisacc::updates::native::ApplicationUpdateOutcome()> runUpdate;
    std::function<void()> pause;
    // Reopen only a verified applied target or a verified restored original.
    // The host owns the process launch and returns whether it was accepted.
    std::function<bool(iisacc::updates::native::ApplicationUpdateOutcome)> relaunchApplication;
};

/// Retry transient stop failures, then wait for the caller and exclusive gate.
/// At most `attempts` observations are made; no callback is retained. Exceptions
/// are reported as failures and neither a failed stop nor an unknown process
/// state may execute the transaction. A successful apply is followed once by
/// relaunch; rollback attempts to reopen the original but remains a failure.
/// A missing job never launches an app. Synchronization is owned by the caller.
[[nodiscard]] ManagedWorkerLoopResult runManagedWorkerLoop(
    long waitForPid, unsigned attempts, const ManagedWorkerLoopServices &services) noexcept;
