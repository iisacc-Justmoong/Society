#include "Society/Native/ManagedProductRemoval.h"
#include "Shared/UninstallInventory.h"

#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
namespace fs = std::filesystem;
void check(bool value, const char *message) { if (!value) throw std::runtime_error(message); }
void write(const fs::path &path, const char *value) {
    std::ofstream file(path);
    file << value;
    if (!file) throw std::runtime_error("Cannot write the uninstall fixture");
}
}

int main()
{
    using Result = ManagedProductRemovalResult;
    using Preparation = ManagedProductPreparationResult;
    using Cleanup = ManagedProductCleanupResult;
    std::vector<std::string> calls;
    bool trust = true, stopSucceeded = true, running = false, absent = true;
    int trustChecks = 0;
    ManagedProductPreparationServices prepare{
        [&] { calls.emplace_back("trust"); ++trustChecks; return trust; },
        [&] { calls.emplace_back("quit"); return stopSucceeded; }};
    check(prepareManagedProductRemoval(prepare) == Preparation::ready &&
          calls == std::vector<std::string>({"trust", "quit", "trust"}),
          "a trusted app is reverified after its normal quit completes");
    calls.clear(); trust = false;
    check(prepareManagedProductRemoval(prepare) == Preparation::invalid &&
          calls == std::vector<std::string>({"trust"}), "an untrusted app must never receive a quit request");
    calls.clear(); trust = true; stopSucceeded = false;
    check(prepareManagedProductRemoval(prepare) == Preparation::running &&
          calls == std::vector<std::string>({"trust", "quit"}),
          "a canceled or unconfirmed quit must not proceed to removal");
    calls.clear(); stopSucceeded = true; trustChecks = 0;
    prepare.trustedAndUnchanged = [&] { calls.emplace_back("trust"); return ++trustChecks == 1; };
    check(prepareManagedProductRemoval(prepare) == Preparation::invalid &&
          calls == std::vector<std::string>({"trust", "quit", "trust"}),
          "an app replaced while quitting must not be removed");
    check(prepareManagedProductRemoval({}) == Preparation::invalid, "missing preparation capabilities fail closed");

    Cleanup cleanup = Cleanup::removed;
    ManagedProductRemovalServices services{
        [&] { calls.emplace_back("trust"); return trust; },
        [&] { calls.emplace_back("running"); return running; },
        [&] { calls.emplace_back("uninstall"); return cleanup; },
        [&] { calls.emplace_back("absent"); return absent; }};
    calls.clear();
    check(removeManagedProduct(services) == Result::removed &&
          calls == std::vector<std::string>({"trust", "running", "trust", "uninstall", "absent"}),
          "success requires a verified stopped app and observed absence");
    calls.clear(); trust = false;
    check(removeManagedProduct(services) == Result::invalid && calls == std::vector<std::string>({"trust"}),
          "an untrusted bundle must not be removed");
    calls.clear(); trust = true; running = true;
    check(removeManagedProduct(services) == Result::running &&
          calls == std::vector<std::string>({"trust", "running"}), "a running app must not be removed");
    calls.clear(); running = false; cleanup = Cleanup::failed;
    check(removeManagedProduct(services) == Result::failed && calls.back() == "uninstall",
          "a refused cleanup cannot report success");
    calls.clear(); cleanup = Cleanup::partial;
    check(removeManagedProduct(services) == Result::recoveryRequired && calls.back() == "uninstall",
          "a partial cleanup requires attention");
    calls.clear(); cleanup = Cleanup::removed; absent = false;
    check(removeManagedProduct(services) == Result::recoveryRequired && calls.back() == "absent",
          "a remaining path cannot be reported removed");
    check(removeManagedProduct({}) == Result::invalid, "missing removal capabilities fail closed");

    // Exercise the actual shared Uninstaller cleaner using only a private
    // CTest fixture. User files are outside the explicit app allowlist.
    const fs::path root = fs::path(SOCIETY_TEST_DIRECTORY) / "managed-product-uninstall";
    fs::create_directories(root);
    const fs::path app = root / "Dreamscapes.app";
    const fs::path data = root / "personal-data";
    fs::create_directories(app / "Contents" / "MacOS");
    fs::create_directories(data);
    write(app / "Contents" / "MacOS" / "Dreamscapes", "fixture app");
    write(data / "document.txt", "keep");
#if defined(_WIN32)
    // Creating symlinks on Windows can require a privilege the test user does
    // not have. The remaining ownership/protection assertions still apply.
    std::error_code linkError;
    fs::create_directory_symlink(data, app / "linked-personal-data", linkError);
#else
    fs::create_directory_symlink(data, app / "linked-personal-data");
#endif
    auto identity = society::uninstall::OwnedIdentity{}.execute(app);
    check(identity.ok && identity.value.directory, "the fixture app identity must be observed");
    identity.value.purpose = "verified fixture package";
    society::uninstall::InventorySnapshot snapshot{{identity.value}, {app / "Contents"}};
    auto denied = society::uninstall::Cleaner({app}).execute({snapshot, true, true});
    check(!denied.ok && fs::exists(app / "Contents" / "MacOS" / "Dreamscapes"),
          "a protected location inside the bundle blocks all cleanup");
    snapshot.protectedPaths = {data};
    const auto removed = society::uninstall::Cleaner({app}).execute({snapshot, true, true});
    check(removed.ok && !fs::exists(app) && fs::exists(data / "document.txt"),
          "Uninstaller removes only the app and preserves personal data");

    const auto replaced = root / "Replaced.app";
    fs::create_directories(replaced);
    write(replaced / "old.txt", "old");
    auto old = society::uninstall::OwnedIdentity{}.execute(replaced);
    check(old.ok, "the original fixture identity must be observed");
    old.value.purpose = "verified fixture package";
    fs::rename(replaced, root / "Original.app");
    fs::create_directories(replaced);
    write(replaced / "user.txt", "keep");
    const auto changed = society::uninstall::Cleaner({replaced}).execute({{{old.value}, {data}}, true, true});
    check(!changed.ok && fs::exists(replaced / "user.txt"),
          "a replacement at the selected path must never be deleted");
}
