#include "Society/Native/ManagedProductRemoval.h"

#include <stdexcept>
#include <string>
#include <vector>

namespace {
void check(bool value, const char *message) { if (!value) throw std::runtime_error(message); }
}

int main()
{
    using Result = ManagedProductRemovalResult;
    std::vector<std::string> calls;
    bool trust = true, running = false, moved = true, same = true, restore = true, permissionDenied = false;
    int checks = 0;
    ManagedProductRemovalServices services{
        [&] { calls.emplace_back("trust"); return trust; },
        [&] { calls.emplace_back("running"); ++checks; return running; },
        [&]() -> ManagedProductTrashAttempt {
            calls.emplace_back("trash");
            if (permissionDenied) return {ManagedProductTrashAttempt::Status::permissionDenied, {}};
            return moved ? ManagedProductTrashAttempt{ManagedProductTrashAttempt::Status::moved, "/trash/App.app"}
                         : ManagedProductTrashAttempt{ManagedProductTrashAttempt::Status::failed, {}};
        },
        [&]() -> std::optional<std::filesystem::path> {
            calls.emplace_back("authorizedTrash");
            return moved ? std::optional<std::filesystem::path>("/trash/App.app") : std::nullopt;
        },
        [&](const auto &) { calls.emplace_back("identity"); return same; },
        [&](const auto &) { calls.emplace_back("restore"); return restore; }};
    check(removeManagedProduct(services) == Result::removed, "verified stopped app must be moved");
    check(calls == std::vector<std::string>({"trust", "running", "trust", "trash", "identity", "running"}),
          "trust and process state must surround the single Trash move");
    calls.clear(); checks = 0; trust = false;
    check(removeManagedProduct(services) == Result::invalid && calls == std::vector<std::string>({"trust"}),
          "an untrusted bundle must not be moved");
    calls.clear(); trust = true; running = true;
    check(removeManagedProduct(services) == Result::running &&
          calls == std::vector<std::string>({"trust", "running"}), "a running app must not be moved");
    calls.clear(); running = false; same = false;
    check(removeManagedProduct(services) == Result::invalid && calls.back() == "restore",
          "an unexpected moved identity must be restored");
    calls.clear(); restore = false;
    check(removeManagedProduct(services) == Result::recoveryRequired,
          "a failed restoration must remain an explicit recovery state");
    calls.clear(); same = true; restore = true; moved = false;
    check(removeManagedProduct(services) == Result::failed && calls.back() == "trash",
          "a failed move is not reported as a completed removal");
    calls.clear(); permissionDenied = true; moved = true;
    check(removeManagedProduct(services) == Result::removed &&
          calls == std::vector<std::string>({"trust", "running", "trust", "trash", "trust", "running", "trust", "authorizedTrash", "identity", "running"}),
          "permission fallback must revalidate the exact stopped app before asking for authorization");
    calls.clear(); moved = false;
    check(removeManagedProduct(services) == Result::failed && calls.back() == "authorizedTrash",
          "canceled or refused authorization is not reported as removal");
    calls.clear(); moved = true; same = false;
    check(removeManagedProduct(services) == Result::invalid && calls.back() == "restore",
          "an unexpected identity after the authorized move is not reported as removed");
    same = true;
    auto authorizedTrash = services.moveToTrashWithAuthorization;
    services.moveToTrashWithAuthorization = {};
    calls.clear();
    check(removeManagedProduct(services) == Result::failed && calls.back() == "trash",
          "an unavailable authorization capability must not produce success");
    services.moveToTrashWithAuthorization = authorizedTrash;
    calls.clear(); moved = true; checks = 0;
    services.running = [&] { calls.emplace_back("running"); return ++checks > 1; };
    check(removeManagedProduct(services) == Result::running && calls.back() == "running",
          "an app starting before the authorization request must not be moved");
    calls.clear(); checks = 0;
    services.running = [&] { calls.emplace_back("running"); return false; };
    services.trustedAndUnchanged = [&] { calls.emplace_back("trust"); return ++checks < 3; };
    check(removeManagedProduct(services) == Result::invalid && calls.back() == "trust",
          "an identity change before the authorization request must not be moved");
    services.trustedAndUnchanged = [&] { calls.emplace_back("trust"); return trust; };
    permissionDenied = false;
    moved = true; calls.clear(); checks = 0;
    services.running = [&] { calls.emplace_back("running"); return ++checks > 1; };
    check(removeManagedProduct(services) == Result::running && calls.back() == "restore",
          "a process that appears during the move triggers restoration");
}
