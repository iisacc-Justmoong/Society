#include "Shared/UninstallLifecycleGate.h"
#include "Shared/UninstallInventory.h"

#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <system_error>
#if !defined(_WIN32)
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;
using namespace society::uninstall;

namespace {
void check(bool value, const char *message) {
    if (!value) throw std::runtime_error(message);
}
}

int main() {
    try {
        const auto root = fs::path(SOCIETY_TEST_DIRECTORY) /
            ("uninstall-gate-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        fs::create_directories(root);
        // The gate directory must go through the same protected preparation as
        // the product, so inherited ACEs (Windows capability SID) are replaced.
        check(PrivateDirectory{}.execute(root).ok, "Could not prepare the private lifecycle gate directory");
        const auto lock = root / "lifecycle.lock";
        {
            auto first = LifecycleGate(lock).execute(GateMode::Shared);
            auto second = LifecycleGate(lock).execute(GateMode::Shared);
            check(first.ok && second.ok, "Application processes cannot share the lifecycle gate");
            check(!LifecycleGate(lock).execute(GateMode::Exclusive).ok,
                  "Uninstaller acquired the gate while an application was active");
#if !defined(_WIN32)
            const auto child = ::fork();
            check(child >= 0, "Cannot start the isolated gate peer");
            if (child == 0) {
                const auto blocked = LifecycleGate(lock).execute(GateMode::Exclusive);
                _exit(blocked.ok ? 1 : 0);
            }
            int status = 0;
            check(::waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0,
                  "Another process bypassed the active shared gate");
#endif
        }
        {
            auto exclusive = LifecycleGate(lock).execute(GateMode::Exclusive);
            check(exclusive.ok, "Uninstaller could not acquire the quiesced gate");
            check(!LifecycleGate(lock).execute(GateMode::Shared).ok,
                  "An application could restart while cleanup held the gate");
        }
        check(LifecycleGate(lock).execute(GateMode::Shared).ok,
              "The lifecycle gate was not released when its owner exited");
        const auto target = root / "unrelated";
        fs::create_directory(target);
        const auto link = root / "redirected";
        std::error_code error;
        fs::create_directory_symlink(target, link, error);
        if (!error) check(!LifecycleGate(link / "lifecycle.lock").execute(GateMode::Exclusive).ok,
                          "A redirected gate parent was accepted");
        std::cout << "UNINSTALL_GATE_OK\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
