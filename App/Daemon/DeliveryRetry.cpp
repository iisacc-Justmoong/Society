#include "DeliveryRetry.h"

#include <algorithm>
#include <limits>

namespace society::daemon {

DeliveryRetryResult DeliveryRetry::execute(const DeliveryRetryInput &input) const {
    constexpr qint64 initialDelayMs = 1000;
    constexpr qint64 maximumDelayMs = 30000;
    const auto now = std::max<qint64>(0, input.nowMs);
    DeliveryRetryResult result{input.state};
    if (result.state.selected != input.selection) {
        result.state = {input.selection, now, initialDelayMs};
    }
    if (input.running && !input.selection.isEmpty() && input.runningDirectory == input.selection) {
        // A successful service resets the backoff so a subsequent unexpected
        // stop can be retried immediately.
        result.state.nextAttemptMs = now;
        result.state.delayMs = initialDelayMs;
        return result;
    }
    result.stopCurrent = input.running;
    if (input.selection.isEmpty() || now < result.state.nextAttemptMs) return result;
    const auto delay = std::clamp(result.state.delayMs, initialDelayMs, maximumDelayMs);
    result.startSelected = true;
    result.state.nextAttemptMs = now > std::numeric_limits<qint64>::max() - delay
        ? std::numeric_limits<qint64>::max() : now + delay;
    result.state.delayMs = std::min(delay * 2, maximumDelayMs);
    return result;
}

} // namespace society::daemon
