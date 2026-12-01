#include "Uninstaller/UninstallProcessSelection.h"
#include "Uninstaller/UninstallProcessStop.h"

#include <filesystem>
#include <iostream>
#include <stdexcept>

using namespace society::uninstall;
namespace fs = std::filesystem;

int main() {
    try {
        const auto root = fs::absolute(fs::path(SOCIETY_TEST_DIRECTORY)) / "Product";
        const auto app = root / "Society" / "bin" / "Society";
        const auto daemon = root / "Daemon" / "bin" / "Daemon";
        const std::vector<ProcessObservation> observed{
            {41, app, true}, {42, daemon, true}, {43, root / "Other" / "Society", true},
            {45, app, true}, {0, app, true}};
        const auto selected = selectSocietyProcesses({app, daemon}, observed, 45);
        if (!selected.ok || selected.processes.size() != 2 || selected.processes[0].pid != 41 || selected.processes[1].pid != 42)
            throw std::runtime_error("Process selection did not restrict the owner, exact path and own PID");
        const auto invalid = selectSocietyProcesses({fs::path("relative")}, observed, 45);
        if (invalid.ok) throw std::runtime_error("A relative executable path was accepted");
        const auto anotherUser = selectSocietyProcesses({app}, {{44, app, false}}, 45);
        if (anotherUser.ok) throw std::runtime_error("An installation in use by another user was accepted");
        int observations = 0, requests = 0;
        const ProcessStopActions exiting{
            [&] { return ProcessSelectionResult{true, {}, ++observations <= 2
                ? std::vector<ProcessObservation>{{41, daemon, true}} : std::vector<ProcessObservation>{}}; },
            [&](const ProcessObservation &) { ++requests; return UninstallStepResult{false, "No shutdown channel"}; },
            [] { return false; }};
        if (!stopObservedSocietyProcesses(exiting).ok || requests != 1)
            throw std::runtime_error("A service already exiting was reported as still running");
        const ProcessStopActions remaining{
            [&] { return ProcessSelectionResult{true, {}, {{41, daemon, true}}}; },
            [](const ProcessObservation &) { return UninstallStepResult{false, "Stop the older service"}; },
            [] { return false; }};
        const auto blocked = stopObservedSocietyProcesses(remaining);
        if (blocked.ok || blocked.error != "Stop the older service")
            throw std::runtime_error("A service still running after the deadline was accepted");
        std::cout << "UNINSTALL_PROCESS_SELECTION_OK\n";
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
