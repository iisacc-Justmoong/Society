#include "Uninstaller/UninstallJob.h"
#include "Shared/UninstallLifecycleGate.h"

#include <QCoreApplication>
#include <QDir>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <stdexcept>

namespace fs = std::filesystem;
using namespace society::uninstall;

namespace {
void check(bool value, const char *message) { if (!value) throw std::runtime_error(message); }
void write(const fs::path &path, const std::string &value) {
    fs::create_directories(path.parent_path());
    std::ofstream output(path); output << value;
    check(bool(output), "Cannot write uninstall fixture");
}
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    try {
        const auto root = fs::path(SOCIETY_TEST_DIRECTORY) /
            ("uninstall-job-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        const auto home = root / "home";
        const auto data = home / "data" / "Society";
        const auto cache = home / "cache" / "Society";
        const auto genericCache = home / "cache";
        const auto genericConfig = home / "config";
        const auto selection = genericConfig / "iisacc" / "Society" / "storage.json";
        const auto shared = home / "personal.societycontainer";
        const auto personal = shared / "Files" / "keep.txt";
        write(personal, "personal data");
        write(selection, "{\"schemaVersion\":1,\"containerId\":\"id\",\"path\":\"" + shared.string() + "\"}");
        const LocationInputs locations{DesktopPlatform::MacOS, home, data, cache, genericCache, genericConfig};
        const RuntimeInventoryInputs runtime{locations, selection, {}};
        std::mutex mutex;
        auto recorded = recordRuntimeSocietyInventory(runtime, {}, mutex);
        check(recorded.ok && recorded.snapshot.owned.size() == 2, "Cannot prepare recorded app data");
        write(cache / "owned.txt", "cache");
        const auto product = root / "Product";
        const auto self = product / "Uninstaller.app" / "Contents" / "MacOS" / "Uninstaller";
        const auto layout = installationLayout(DesktopPlatform::MacOS, self);
        check(layout.ok, "Cannot derive fixture installation");
        for (const auto &package : layout.packages) { fs::create_directories(package); write(package / "fixture.txt", "app"); }
        write(product / ".iisdkbuilder-package", "iiSDKBuilder product package\n");
        write(product / "Icon\r", "generated folder icon");
        const auto gateRoot = home / "cache" / "iisacc" / "society-lifecycle";
        std::vector<std::string> calls;
        const auto step = [&](const char *name) {
            return [&, name] { calls.emplace_back(name); return UninstallStepResult{true, {}}; };
        };
        UninstallJobPorts ports{step("validate"), step("disable"), step("stop"), step("verify"),
            [&](const InventorySnapshot &snapshot, const std::vector<fs::path> &allowed) {
                const auto removed = Cleaner(allowed).execute({snapshot, true, true});
                return UninstallStepResult{removed.ok, removed.error};
            }};
        const UninstallJobInputs input{runtime, layout, QString::fromStdString(gateRoot.string())};
        const auto cancelled = runUninstallJob(false, input, ports);
        check(cancelled.sequence.cancelled && calls.empty() && fs::exists(personal) && fs::exists(cache),
              "An unconfirmed uninstall changed the fixture");
        check(PrivateDirectory{}.execute(gateRoot).ok, "Cannot prepare the lifecycle fixture");
        {
            auto running = LifecycleGate(gateRoot / "active.lock").execute(GateMode::Shared);
            check(running.ok, "Cannot simulate an active Society process");
            const auto blocked = runUninstallJob(true, input, ports);
            check(!blocked.sequence.ok && blocked.sequence.failedStep == "exclusive-gate" &&
                      fs::exists(cache / "owned.txt") && fs::exists(personal),
                  "Uninstall removed data while a Society process held the gate");
        }
        {
            auto handoffPorts = ports;
            handoffPorts.systemManagedPackages = true;
            handoffPorts.removeApplications = [](const InventorySnapshot &, const std::vector<fs::path> &) {
                return UninstallStepResult{true, {}, true};
            };
            const auto pending = runUninstallJob(true, input, handoffPorts);
            check(pending.sequence.pending && !pending.sequence.ok && fs::exists(layout.selfPackage) && fs::exists(personal),
                  "An accepted system handoff was not reported as pending");
            check(!LifecycleGate(gateRoot / "active.lock").execute(GateMode::Shared).ok,
                  "The lifecycle gate was released before the pending handoff finished");
        }
        const auto removed = runUninstallJob(true, input, ports);
        check(removed.sequence.ok && removed.unrecorded.empty(), "The isolated uninstall did not complete");
        check(!fs::exists(data) && !fs::exists(cache) && !fs::exists(layout.packages[0]) && !fs::exists(layout.packages[2]),
              "Recorded app data or packages remained");
        check(!fs::exists(product), "The empty verified product directory and its builder metadata remained");
        check(!fs::exists(gateRoot), "The lifecycle cache remained after completed removal");
        check(fs::exists(personal) && fs::exists(selection), "A shared drive or selection was deleted");
        const auto otherProduct = root / "OtherProduct";
        const auto otherSelf = otherProduct / "Uninstaller.app" / "Contents" / "MacOS" / "Uninstaller";
        const auto otherLayout = installationLayout(DesktopPlatform::MacOS, otherSelf);
        for (const auto &package : otherLayout.packages) { fs::create_directories(package); write(package / "fixture.txt", "app"); }
        write(otherProduct / ".iisdkbuilder-package", "iiSDKBuilder product package\n");
        write(otherProduct / "user-note.txt", "keep");
        const UninstallJobInputs otherInput{runtime, otherLayout, QString::fromStdString(gateRoot.string())};
        const auto preserved = runUninstallJob(true, otherInput, ports);
        check(preserved.sequence.ok && fs::exists(otherProduct / "user-note.txt") &&
                  std::find(preserved.unrecorded.begin(), preserved.unrecorded.end(), otherProduct) != preserved.unrecorded.end(),
              "Unknown product-directory contents were removed or omitted from the result");
        std::cout << "UNINSTALL_JOB_OK\n";
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
