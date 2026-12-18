#include "FirstLaunchMetrics.h"
#include <atomic>
#include <cstdlib>
#include <chrono>
#include <memory>
#include <string>
#include <thread>
using namespace std::chrono_literals;
using namespace first_launch_metrics;

void check(bool condition) { if (!condition) std::abort(); }

int main(int argc, char** argv) {
    if (argc == 4) {
        Config native{true, true, argv[1], "society", "macos", "1.2.3", argv[2]};
        const std::string expected = argv[3];
        if (expected == "disabled") native.enabled = false;
        if (expected == "exit") {
            const auto before = std::chrono::steady_clock::now();
            schedule_native_for_test(native);
            check(std::chrono::steady_clock::now() - before < 100ms);
            // Let the worker enter its stalled local request, then let the
            // process end without joining or waiting for the 3-second timeout.
            std::this_thread::sleep_for(300ms);
            return 0;
        }
        const auto result = execute_native_for_test(native);
        check((expected == "reported" && result == Result::reported) ||
              (expected == "failed" && result == Result::failed) ||
              ((expected == "skipped" || expected == "disabled") && result == Result::skipped));
        return 0;
    }
    Config config{true, true, "settings/first_launch_reported", "society", "macos", "1.2.3", "https://example.invalid"};
    bool marker = false, success = true;
    int sends = 0, writes = 0;
    Actions actions{
        [&] { return marker; },
        [&](std::string_view body) {
            ++sends;
            check(body == R"({"product":"society","platform":"macos","app_version":"1.2.3"})");
            return success;
        },
        [&] { marker = true; ++writes; }
    };
    auto disabled = config;
    disabled.enabled = false;
    check(execute(disabled, actions) == Result::skipped && sends == 0);
    disabled = config;
    disabled.direct_distribution = false;
    check(execute(disabled, actions) == Result::skipped && sends == 0);
    success = false;
    check(execute(config, actions) == Result::failed && !marker && sends == 1 && writes == 0);
    success = true;
    check(execute(config, actions) == Result::reported && marker && sends == 2 && writes == 1);
    check(execute(config, actions) == Result::skipped && sends == 2 && writes == 1);
    auto invalid = config;
    invalid.app_version = "1.2.3+identifier";
    check(execute(invalid, actions) == Result::skipped && sends == 2);

    // The scheduling call cannot wait for a stalled or offline transport.
    auto entered = std::make_shared<std::atomic_bool>(false);
    auto release = std::make_shared<std::atomic_bool>(false);
    auto finished = std::make_shared<std::atomic_bool>(false);
    Actions slow{
        [] { return false; },
        [entered, release, finished](std::string_view) {
            entered->store(true);
            while (!release->load()) std::this_thread::sleep_for(1ms);
            finished->store(true);
            return false;
        },
        [] { check(false && "failed transport must not mark"); }
    };
    const auto before = std::chrono::steady_clock::now();
    schedule(config, std::move(slow));
    check(std::chrono::steady_clock::now() - before < 100ms);
    const auto limit = std::chrono::steady_clock::now() + 2s;
    while (!entered->load() && std::chrono::steady_clock::now() < limit) std::this_thread::sleep_for(1ms);
    check(entered->load());
    release->store(true);
    while (!finished->load() && std::chrono::steady_clock::now() < limit) std::this_thread::sleep_for(1ms);
    check(finished->load());
}
