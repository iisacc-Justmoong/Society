#include "Daemon/DeliveryRetry.h"
#include "Shared/AutoreleasePool.h"

#include <iostream>
#include <memory>
#include <stdexcept>

using namespace society::daemon;

int main() {
    try {
        int executed = 0;
        society::withAutoreleasePool([&] { ++executed; });
        if (executed != 1) throw std::runtime_error("The platform scope did not run its operation once");
        const auto value = society::withAutoreleasePoolValue([] { return std::make_unique<int>(42); });
        if (!value || *value != 42) throw std::runtime_error("The platform scope lost a move-only result");
        try {
            society::withAutoreleasePool([] { throw std::runtime_error("fixture"); });
            throw std::logic_error("The platform scope swallowed an exception");
        } catch (const std::runtime_error &) {}
        DeliveryRetry policy;
        DeliveryRetryState state;
        const QString first = QStringLiteral("/fixture/first/helpers/v1");
        const QString second = QStringLiteral("/fixture/second/helpers/v1");
        int attempts = 0;
        for (qint64 now = 0; now < 1000 * 1000; now += 1000) {
            const auto next = policy.execute({state, first, {}, false, now});
            state = next.state;
            if (next.startSelected) ++attempts;
        }
        if (attempts > 40 || attempts < 10)
            throw std::runtime_error("Repeated delivery failures were not rate-limited");
        const auto changed = policy.execute({state, second, first, true, 1000000});
        if (!changed.stopCurrent || !changed.startSelected)
            throw std::runtime_error("Changing the selected drive did not switch the delivery service immediately");
        const auto running = policy.execute({changed.state, second, second, true, 1000001});
        if (running.stopCurrent || running.startSelected)
            throw std::runtime_error("An already running delivery service was restarted");
        const auto stopped = policy.execute({running.state, second, {}, false, 1000002});
        if (!stopped.startSelected)
            throw std::runtime_error("A previously healthy delivery service was not retried promptly");
        const auto cleared = policy.execute({stopped.state, {}, second, true, 1000003});
        if (!cleared.stopCurrent || cleared.startSelected)
            throw std::runtime_error("Clearing the selected drive did not stop the previous service");
        std::cout << "DAEMON_DELIVERY_RETRY_OK\n";
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
