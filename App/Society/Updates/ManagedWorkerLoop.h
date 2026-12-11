#pragma once

#include <iiUpdateManager/ApplicationUpdate.h>
#include <functional>
#include <optional>

/// Distinguish a completed transaction from bounded waits and failures; the
/// caller retains ownership of the durable journal on every failure.
enum class ManagedWorkerLoopResult {
    completed, stop_timeout, wait_timeout, process_error, update_failed, invalid_services, callback_error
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
};

/// Retry transient stop failures, then wait for the caller and exclusive gate.
/// At most `attempts` observations are made; no callback is retained. Exceptions
/// are reported as failures and neither a failed stop nor an unknown process
/// state may execute the transaction. Synchronization is owned by the caller.
[[nodiscard]] ManagedWorkerLoopResult runManagedWorkerLoop(
    long waitForPid, unsigned attempts, const ManagedWorkerLoopServices &services) noexcept;
