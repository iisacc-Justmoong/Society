#include "Shared/SocietyInventoryRuntime.h"

#include <QThreadPool>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;
using namespace society::uninstall;

namespace {
void check(bool condition, const char *message) {
    if (!condition) throw std::runtime_error(message);
}
void write(const fs::path &path, const std::string &content) {
    fs::create_directories(path.parent_path());
    std::ofstream stream(path, std::ios::binary);
    stream << content;
    check(bool(stream), "Could not write isolated settings");
}
}

int main() {
    try {
        const auto root = fs::path(SOCIETY_TEST_DIRECTORY) /
            ("uninstall-runtime-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        const auto home = root / "home";
        const auto data = home / "Library" / "Application Support" / "iisacc" / "Society";
        const auto cache = home / "Library" / "Caches" / "iisacc" / "Society";
        const auto genericCache = home / "Library" / "Caches";
        const auto genericConfig = home / "Library" / "Preferences";
        const auto selection = genericConfig / "iisacc" / "Society" / "storage.json";
        const auto drive = data / "offline.societycontainer";
        // A missing external drive still has to be protected by its stored path.
        write(selection, "{\"schemaVersion\":1,\"containerId\":\"id\",\"path\":\"" + drive.string() + "\"}");
        const LocationInputs locations{DesktopPlatform::MacOS, home, data, cache, genericCache, genericConfig};
        const RuntimeInventoryInputs runtime{locations, selection, {}};
        std::mutex processMutex;
        const auto preview = readProtectedSocietyPaths(runtime, {});
        check(preview.ok && std::find(preview.paths.begin(), preview.paths.end(), drive) != preview.paths.end() &&
                  !fs::exists(data / "Uninstall"), "Protection preview created application data or omitted the drive");
        auto state = recordRuntimeSocietyInventory(runtime, {}, processMutex);
        check(state.ok && std::find(state.snapshot.protectedPaths.begin(), state.snapshot.protectedPaths.end(), drive)
                  != state.snapshot.protectedPaths.end(), "An offline selected drive was not protected");
        check(std::none_of(state.snapshot.owned.begin(), state.snapshot.owned.end(),
                  [&](const auto &entry) { return entry.path == data; }),
              "The parent of an offline selected drive was accepted as disposable");
        const auto later = home / "external" / "later.societycontainer";
        state = recordRuntimeSocietyInventory(runtime, later, processMutex);
        check(state.ok && std::find(state.snapshot.protectedPaths.begin(), state.snapshot.protectedPaths.end(), later)
                  != state.snapshot.protectedPaths.end(), "A newly selected drive was not protected");
        const auto realDrive = home / "private" / "physical.societycontainer";
        const auto aliasDrive = home / "external" / "alias.societycontainer";
        fs::create_directories(realDrive);
        fs::create_directories(aliasDrive.parent_path());
        std::error_code linkError;
        fs::create_directory_symlink(realDrive, aliasDrive, linkError);
        if (!linkError) {
            state = recordRuntimeSocietyInventory(runtime, aliasDrive, processMutex);
            check(state.ok && std::find(state.snapshot.protectedPaths.begin(), state.snapshot.protectedPaths.end(), fs::canonical(realDrive))
                      != state.snapshot.protectedPaths.end(), "A drive alias did not protect the physical target");
        }
        const auto queuedDrive = home / "external" / "queued.societycontainer";
        std::atomic_bool workerSucceeded{true};
        QThreadPool worker;
        worker.setMaxThreadCount(1);
        worker.start([&] { if (!recordRuntimeSocietyInventory(runtime, queuedDrive, processMutex).ok) workerSucceeded = false; });
        worker.start([&] { if (!recordRuntimeSocietyInventory(runtime, {}, processMutex).ok) workerSucceeded = false; });
        check(worker.waitForDone(10000) && workerSucceeded.load(), "The serial inventory worker did not finish");
        state = recordRuntimeSocietyInventory(runtime, {}, processMutex);
        check(state.ok && std::find(state.snapshot.protectedPaths.begin(), state.snapshot.protectedPaths.end(), queuedDrive)
                  != state.snapshot.protectedPaths.end(), "A queued drive selection was lost");
        write(selection, "{broken");
        check(!recordRuntimeSocietyInventory(runtime, {}, processMutex).ok, "A corrupt shared selection did not stop inventory changes");
        std::cout << "UNINSTALL_RUNTIME_OK\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
