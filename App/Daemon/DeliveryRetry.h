#pragma once

#include <QString>

namespace society::daemon {

/// Retry state belongs to the caller and contains no resource handles. Times
/// are monotonic milliseconds supplied by the same external clock.
struct DeliveryRetryState final {
    QString selected;
    qint64 nextAttemptMs = 0;
    qint64 delayMs = 1000;
};

/// One current selection and service observation. The caller owns all paths
/// and must serialize this state with starting and stopping the service.
struct DeliveryRetryInput final {
    DeliveryRetryState state;
    QString selection;
    QString runningDirectory;
    bool running = false;
    qint64 nowMs = 0;
};

/// Actions are advisory and ordered: stop the previous service first, then
/// attempt to start the selected one. State is returned even on no action.
struct DeliveryRetryResult final {
    DeliveryRetryState state;
    bool stopCurrent = false;
    bool startSelected = false;
};

/// Bounds repeated failed starts without delaying a changed selection. It
/// neither starts a service nor observes an ambient clock or filesystem.
class DeliveryRetry final {
public:
    [[nodiscard]] DeliveryRetryResult execute(const DeliveryRetryInput &) const;
};

} // namespace society::daemon
