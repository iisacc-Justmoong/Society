#include "Uninstaller/UninstallSequence.h"

#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace society::uninstall;

namespace {
void check(bool value, const char *message) { if (!value) throw std::runtime_error(message); }
}

int main() {
    try {
        const std::vector<std::string> expected{"disable-services", "stop-processes", "exclusive-gate", "verify-services",
            "lock-and-refresh-selection", "remove-data", "remove-apps"};
        for (std::size_t failAt = 0; failAt <= expected.size(); ++failAt) {
            std::vector<std::string> calls;
            const auto action = [&](std::size_t index) {
                return [&, index] {
                    calls.push_back(expected[index]);
                    return UninstallStepResult{index != failAt, index == failAt ? "fixture failure" : ""};
                };
            };
            UninstallActions actions{action(0), action(1), action(2), action(3), action(4), action(5), action(6)};
            const auto result = executeUninstall(false, actions);
            check(!result.ok && result.cancelled && calls.empty(), "An unconfirmed request performed an action");
            const auto completed = executeUninstall(true, actions);
            check(completed.ok == (failAt == expected.size()), "The sequence returned the wrong outcome");
            check(calls.size() == std::min(failAt + 1, expected.size()), "An action ran after a failure");
            for (std::size_t i = 0; i < calls.size(); ++i)
                check(calls[i] == expected[i], "Destructive actions ran in the wrong order");
            if (!completed.ok) check(completed.error == "fixture failure", "The failing step was not reported");
        }
        std::vector<std::string> calls;
        UninstallActions incomplete{};
        incomplete.disableServices = [&] { calls.push_back("unexpected"); return UninstallStepResult{true, {}}; };
        check(!executeUninstall(true, incomplete).ok && calls.empty(),
              "An incomplete lifecycle adapter started a destructive transaction");
        const auto succeed = [] { return UninstallStepResult{true, {}}; };
        UninstallActions throwing{succeed, []() -> UninstallStepResult { throw std::runtime_error("stop failed"); },
                                  succeed, succeed, succeed, succeed, succeed};
        const auto failure = executeUninstall(true, throwing);
        check(!failure.ok && failure.failedStep == "stop-processes" && failure.error == "stop failed" &&
                  failure.completed == std::vector<std::string>{"disable-services"},
              "An exception did not preserve the completed partial steps");
        UninstallActions deferred{succeed, succeed, succeed, succeed, succeed, succeed,
            [] { return UninstallStepResult{true, {}, true}; }};
        const auto pending = executeUninstall(true, deferred);
        check(!pending.ok && pending.pending && pending.completed.size() == expected.size(),
              "A system-managed removal was reported as already complete");
        deferred.stopProcesses = [] { return UninstallStepResult{true, {}, true}; };
        check(!executeUninstall(true, deferred).pending,
              "A lifecycle prerequisite was incorrectly allowed to remain pending");
        std::cout << "UNINSTALL_SEQUENCE_OK\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
