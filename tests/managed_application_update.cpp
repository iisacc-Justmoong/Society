#include "Society/Updates/ManagedApplicationUpdate.h"
#include "Society/Updates/ManagedRestartProcessSelection.h"
#include "Society/Updates/ManagedWorkerLoop.h"
#include "CTestSupport.h"
#include <iiUpdateManager/ApplicationDelta.h>
#include <iiUpdateManager/ApplicationImage.h>

#include <QTemporaryDir>
#include <filesystem>
#include <fstream>

using namespace iisacc::updates::native;
namespace fs = std::filesystem;

std::string contents(const fs::path &path) {
    std::ifstream file(path); return {std::istreambuf_iterator<char>(file), {}};
}

int main(int argc, char **argv) {
    // Only the selected installation may be stopped. Another installation
    // with the same bundle identifier and an unknown owner remain untouched.
    const fs::path targetBundle = "/managed/Target.app";
    const std::vector<ManagedRestartProcess> observed{
        {41, targetBundle, true}, {42, "/other/Target.app", false}, {41, targetBundle, true}};
    const auto selected = selectManagedRestartProcesses(targetBundle, observed, 99);
    CTEST_CHECK(selected && *selected == std::vector<long>{41});
    const auto none = selectManagedRestartProcesses(targetBundle, {{42, "/other/Target.app", false}}, 99);
    CTEST_CHECK(none && none->empty());
    CTEST_CHECK(!selectManagedRestartProcesses(targetBundle, {{41, targetBundle, false}}, 99));
    CTEST_CHECK(!selectManagedRestartProcesses(targetBundle, {{41, targetBundle, std::nullopt}}, 99));
    CTEST_CHECK(!selectManagedRestartProcesses(targetBundle, {{41, {}, std::nullopt}}, 99));
    CTEST_CHECK(!selectManagedRestartProcesses(targetBundle, {{99, targetBundle, true}}, 99));

    // Transient stop and lock contention must not lose an authorized update.
    int stops = 0, observations = 0, updates = 0, pauses = 0, relaunches = 0;
    const ManagedWorkerLoopServices transient{
        [&] { return ++stops >= 3; },
        [&](long pid) -> std::optional<bool> { CTEST_CHECK(pid == 42); return ++observations == 1; },
        [&] { ++updates; CTEST_CHECK(stops >= 3 && observations >= 2);
              return updates == 1 ? ApplicationUpdateOutcome::busy : ApplicationUpdateOutcome::applied; },
        [&] { ++pauses; },
        [&](ApplicationUpdateOutcome outcome) { CTEST_CHECK(outcome == ApplicationUpdateOutcome::applied); ++relaunches; return true; }};
    CTEST_CHECK(runManagedWorkerLoop(42, 8, transient) == ManagedWorkerLoopResult::completed);
    CTEST_CHECK(stops == 3 && observations == 2 && updates == 2 && pauses == 4 && relaunches == 1);

    // If stopping remains impossible, never touch the journaled transaction.
    stops = updates = pauses = 0;
    auto cannotStop = transient;
    cannotStop.requestProductStop = [&] { ++stops; return false; };
    CTEST_CHECK(runManagedWorkerLoop(42, 3, cannotStop) == ManagedWorkerLoopResult::stop_timeout);
    CTEST_CHECK(stops == 3 && updates == 0);

    // An unknown process state and terminal update errors also fail closed.
    auto unknown = transient;
    unknown.requestProductStop = [] { return true; };
    unknown.processRunning = [](long) -> std::optional<bool> { return std::nullopt; };
    CTEST_CHECK(runManagedWorkerLoop(42, 3, unknown) == ManagedWorkerLoopResult::process_error);
    CTEST_CHECK(updates == 0);
    auto rejected = unknown;
    rejected.processRunning = [](long) -> std::optional<bool> { return false; };
    rejected.runUpdate = [] { return ApplicationUpdateOutcome::rejected; };
    CTEST_CHECK(runManagedWorkerLoop(42, 3, rejected) == ManagedWorkerLoopResult::update_failed);
    CTEST_CHECK(relaunches == 1);

    // A missing job never opens an app; a successful rollback may reopen only
    // the restored original and still reports the update as unsuccessful.
    auto noJob = rejected;
    noJob.runUpdate = [] { return ApplicationUpdateOutcome::no_job; };
    CTEST_CHECK(runManagedWorkerLoop(42, 3, noJob) == ManagedWorkerLoopResult::no_job);
    CTEST_CHECK(relaunches == 1);
    auto rollback = rejected;
    rollback.runUpdate = [] { return ApplicationUpdateOutcome::rolled_back; };
    rollback.relaunchApplication = [&](auto outcome) { CTEST_CHECK(outcome == ApplicationUpdateOutcome::rolled_back); ++relaunches; return true; };
    CTEST_CHECK(runManagedWorkerLoop(42, 3, rollback) == ManagedWorkerLoopResult::update_failed);
    CTEST_CHECK(relaunches == 2);
    auto cannotRelaunch = rejected;
    cannotRelaunch.runUpdate = [] { return ApplicationUpdateOutcome::applied; };
    cannotRelaunch.relaunchApplication = [](auto) { return false; };
    CTEST_CHECK(runManagedWorkerLoop(42, 3, cannotRelaunch) == ManagedWorkerLoopResult::relaunch_failed);

    CTEST_CHECK(argc == 2);
    QTemporaryDir temporary(QString::fromLocal8Bit(argv[1]) + "/managed-update-XXXXXX");
    CTEST_CHECK(temporary.isValid());
    const auto root = fs::canonical(temporary.path().toStdString());
    const auto apps = root / "Applications", cache = root / "cache";
    fs::create_directory(apps); fs::create_directory(cache);
    fs::permissions(apps, fs::perms::owner_all); fs::permissions(cache, fs::perms::owner_all);
    const auto installed = apps / "Test.app", target = cache / "target", staged = cache / "prepared";
    fs::create_directory(installed); fs::create_directory(target);
    std::ofstream(installed / "identity") << "old";
    std::ofstream(target / "identity") << "new";
    const std::string shared(256 * 1024, 'a');
    std::ofstream(installed / "payload", std::ios::binary) << shared;
    std::ofstream(target / "payload", std::ios::binary) << shared;
    fs::create_directories(target / "nested");
    std::ofstream(target / "nested/executable") << "binary";
    fs::permissions(target / "nested/executable", fs::perms::owner_all | fs::perms::group_read);
    fs::create_symlink("nested/executable", target / "linked");
    const auto patch = cache / "application.iupd";
    const auto delta = create_application_delta(installed, target, patch, cache / "base-image", cache / "target-image");
    CTEST_CHECK(delta && delta->statistics.copied_bytes > 0);
    CTEST_CHECK(prepare_application_delta(installed, patch, staged, cache / "base-image", cache / "target-image", *delta));
    const auto originalImage = snapshot_application(staged, cache / "source.iiapp");
    CTEST_CHECK(originalImage && originalImage->sha256 == delta->target.sha256);
    PreparedApplication prepared{staged, "test", "1.0.0", "1.1.0", "macos-arm64",
        delta->target.sha256, delta->target.size, delta->base.sha256, delta->base.size};
    const ManagedApplicationUpdateRequest request{prepared, installed, "com.iisacc.test", "5U49ST9XZH"};
    fs::path launched;
    const ApplicationUpdateCallbacks callbacks{
        [&](const auto &, const fs::path &path, MacBundleIdentity identity) {
            if (identity == MacBundleIdentity::Prepared && contents(path / "identity") == "new") {
                const auto copyImage = cache / "copied.iiapp";
                std::error_code error;
                fs::remove(copyImage, error);
                const auto copied = snapshot_application(path, copyImage);
                if (!copied || copied->size != originalImage->size || copied->sha256 != originalImage->sha256) return false;
            }
            return contents(path / "identity") == (identity == MacBundleIdentity::Original ? "old" : "new");
        }, [](const auto &) { return true; }};
    const ManagedApplicationUpdateServices unavailable{callbacks, [](const auto &) { return true; }, [] { return false; }};
    CTEST_CHECK(scheduleManagedApplicationUpdate(request, unavailable) == ManagedApplicationUpdateResult::rejected);
    CTEST_CHECK(!fs::exists(apps / ".iisacc-update"));
    const ManagedApplicationUpdateServices services{callbacks, [&](const fs::path &gate) { launched = gate; return true; },
                                                     [] { return true; }};
    const auto gate = prepare_application_gate(installed, "test");
    CTEST_CHECK(gate);
    int requestedStop = 0;
    const auto requestGracefulStop = [&](const ApplicationUpdateJob &job) {
        CTEST_CHECK(job.installed == installed && job.product == "test");
        ++requestedStop;
        return true;
    };
    {
        auto running = acquire_application_lease({*gate, ApplicationLeaseMode::running});
        CTEST_CHECK(running);
        CTEST_CHECK(scheduleManagedApplicationUpdate(request, services) == ManagedApplicationUpdateResult::scheduled);
        CTEST_CHECK(launched == *gate);
        CTEST_CHECK(run_application_update(*gate, callbacks, requestGracefulStop) == ApplicationUpdateOutcome::busy);
        CTEST_CHECK(requestedStop == 1);
        CTEST_CHECK(contents(installed / "identity") == "old");
    }
    CTEST_CHECK(run_application_update(*gate, callbacks, requestGracefulStop) == ApplicationUpdateOutcome::applied);
    CTEST_CHECK(requestedStop == 2);
    CTEST_CHECK(contents(installed / "identity") == "new");
    CTEST_CHECK(acquire_application_lease({*gate, ApplicationLeaseMode::running}));

    // A Society release stages and exchanges its complete product directory.
    // Neighbouring managed products are outside the transaction boundary.
    const auto product = apps / "Society", productTarget = cache / "product-target", productStaged = cache / "product-prepared";
    fs::create_directory(product); fs::create_directory(productTarget);
    std::ofstream(product / ".iisdkbuilder-package") << "iiSDKBuilder product package\n";
    std::ofstream(productTarget / ".iisdkbuilder-package") << "iiSDKBuilder product package\n";
    for (const auto *component : {"Society.app", "Daemon.app", "Uninstaller.app"}) {
        fs::create_directory(product / component); fs::create_directory(productTarget / component);
        std::ofstream(product / component / "version") << "old";
        std::ofstream(productTarget / component / "version") << "new";
        std::ofstream(product / component / "payload") << shared;
        std::ofstream(productTarget / component / "payload") << shared;
    }
    fs::create_directory(apps / "Dreamscapes.app");
    std::ofstream(apps / "Dreamscapes.app/data") << "keep";
    const auto bundleDelta = create_application_delta(product, productTarget, cache / "bundle.iibundle",
                                                       cache / "bundle-base", cache / "bundle-target");
    CTEST_CHECK(bundleDelta);
    CTEST_CHECK(prepare_application_delta(product, cache / "bundle.iibundle", productStaged,
                                          cache / "bundle-base", cache / "bundle-target", *bundleDelta));
    PreparedApplication productPrepared{productStaged, "society", "1.0.0", "1.1.0", "macos-arm64",
        bundleDelta->target.sha256, bundleDelta->target.size, bundleDelta->base.sha256, bundleDelta->base.size};
    const ManagedApplicationUpdateRequest productRequest{productPrepared, product, "com.iisacc.society", "5U49ST9XZH",
                                                         ApplicationUpdateUnit::product_directory};
    const ApplicationUpdateCallbacks productCallbacks{
        [](const auto &, const fs::path &tree, MacBundleIdentity identity) {
            const auto expected = identity == MacBundleIdentity::Original ? "old" : "new";
            for (const auto *component : {"Society.app", "Daemon.app", "Uninstaller.app"})
                if (contents(tree / component / "version") != expected) return false;
            return true;
        }, [](const auto &) { return true; }};
    const ManagedApplicationUpdateServices productServices{productCallbacks, [&](const fs::path &path) { launched = path; return true; },
                                                            [] { return true; }};
    CTEST_CHECK(scheduleManagedApplicationUpdate(productRequest, productServices) == ManagedApplicationUpdateResult::scheduled);
    CTEST_CHECK(run_application_update(launched, productCallbacks) == ApplicationUpdateOutcome::applied);
    for (const auto *component : {"Society.app", "Daemon.app", "Uninstaller.app"})
        CTEST_CHECK(contents(product / component / "version") == "new");
    CTEST_CHECK(contents(apps / "Dreamscapes.app/data") == "keep");

    // An older Society worker can apply the bridge because its main bundle
    // keeps the historical name. The bridge's worker can then apply the
    // second complete-directory delta whose main bundle has the new name.
    fs::remove_all(product); fs::remove_all(productTarget); fs::remove_all(productStaged);
    const auto bridge = cache / "bridge-product", renamed = cache / "renamed-product";
    const auto makeProduct = [&](const fs::path &rootPath, const char *mainName, const char *version) {
        fs::create_directory(rootPath);
        std::ofstream(rootPath / ".iisdkbuilder-package") << "iiSDKBuilder product package\n";
        for (const auto *component : {mainName, "Daemon.app", "Uninstaller.app"}) {
            fs::create_directory(rootPath / component);
            std::ofstream(rootPath / component / "version") << version;
            std::ofstream(rootPath / component / "payload") << shared;
        }
    };
    makeProduct(product, "Society.app", "0.1.8");
    makeProduct(bridge, "Society.app", "0.1.9");
    makeProduct(renamed, "iisacc Society.app", "0.1.10");
    const auto first = create_application_delta(product, bridge, cache / "bridge.iibundle",
                                                 cache / "bridge-base", cache / "bridge-target");
    CTEST_CHECK(first && first->statistics.copied_bytes > 0);
    CTEST_CHECK(prepare_application_delta(product, cache / "bridge.iibundle", productStaged,
                                          cache / "bridge-base", cache / "bridge-target", *first));
    const ApplicationUpdateCallbacks bridgeCallbacks{
        [](const auto &, const fs::path &tree, MacBundleIdentity identity) {
            const auto version = identity == MacBundleIdentity::Original ? "0.1.8" : "0.1.9";
            for (const auto *component : {"Society.app", "Daemon.app", "Uninstaller.app"})
                if (contents(tree / component / "version") != version) return false;
            return true;
        }, [](const auto &) { return true; }};
    const ManagedApplicationUpdateServices bridgeServices{bridgeCallbacks, [&](const auto &path) { launched = path; return true; }, [] { return true; }};
    PreparedApplication bridgePrepared{productStaged, "society", "0.1.8", "0.1.9", "macos-arm64",
        first->target.sha256, first->target.size, first->base.sha256, first->base.size};
    CTEST_CHECK(scheduleManagedApplicationUpdate({bridgePrepared, product, "com.iisacc.society", "5U49ST9XZH",
        ApplicationUpdateUnit::product_directory}, bridgeServices) == ManagedApplicationUpdateResult::scheduled);
    CTEST_CHECK(run_application_update(launched, bridgeCallbacks) == ApplicationUpdateOutcome::applied);
    CTEST_CHECK(contents(product / "Society.app/version") == "0.1.9");
    const auto second = create_application_delta(product, renamed, cache / "renamed.iibundle",
                                                  cache / "renamed-base", cache / "renamed-target");
    CTEST_CHECK(second && second->statistics.copied_bytes > 0);
    fs::remove_all(productStaged);
    CTEST_CHECK(prepare_application_delta(product, cache / "renamed.iibundle", productStaged,
                                          cache / "renamed-base", cache / "renamed-target", *second));
    const ApplicationUpdateCallbacks renamedCallbacks{
        [](const auto &, const fs::path &tree, MacBundleIdentity identity) {
            const auto main = identity == MacBundleIdentity::Original ? "Society.app" : "iisacc Society.app";
            const auto version = identity == MacBundleIdentity::Original ? "0.1.9" : "0.1.10";
            return contents(tree / main / "version") == version &&
                contents(tree / "Daemon.app/version") == version && contents(tree / "Uninstaller.app/version") == version;
        }, [](const auto &) { return true; }};
    const ManagedApplicationUpdateServices renamedServices{renamedCallbacks, [&](const auto &path) { launched = path; return true; }, [] { return true; }};
    PreparedApplication renamedPrepared{productStaged, "society", "0.1.9", "0.1.10", "macos-arm64",
        second->target.sha256, second->target.size, second->base.sha256, second->base.size};
    CTEST_CHECK(scheduleManagedApplicationUpdate({renamedPrepared, product, "com.iisacc.society", "5U49ST9XZH",
        ApplicationUpdateUnit::product_directory}, renamedServices) == ManagedApplicationUpdateResult::scheduled);
    CTEST_CHECK(run_application_update(launched, renamedCallbacks) == ApplicationUpdateOutcome::applied);
    CTEST_CHECK(!fs::exists(product / "Society.app") && contents(product / "iisacc Society.app/version") == "0.1.10");
    CTEST_CHECK(contents(apps / "Dreamscapes.app/data") == "keep");

    // Congregation's application-tree delta commits before its public path is
    // renamed. The staged original and an adjacent product remain intact.
    const auto congregation = apps / "Congregation.app", congregationTarget = cache / "congregation-target";
    const auto congregationStage = cache / "congregation-prepared", congregationFinal = apps / "iisacc Congregation.app";
    fs::create_directory(congregation); fs::create_directory(congregationTarget);
    std::ofstream(congregation / "identity") << "old";
    std::ofstream(congregationTarget / "identity") << "new";
    std::ofstream(congregation / "payload") << shared;
    std::ofstream(congregationTarget / "payload") << shared;
    const auto congregationDelta = create_application_delta(congregation, congregationTarget, cache / "congregation.iiapp",
                                                             cache / "congregation-base", cache / "congregation-image");
    CTEST_CHECK(congregationDelta && congregationDelta->statistics.copied_bytes > 0);
    CTEST_CHECK(prepare_application_delta(congregation, cache / "congregation.iiapp", congregationStage,
        cache / "congregation-base", cache / "congregation-image", *congregationDelta));
    PreparedApplication congregationPrepared{congregationStage, "congregation", "0.2.2", "0.2.3", "macos-arm64",
        congregationDelta->target.sha256, congregationDelta->target.size,
        congregationDelta->base.sha256, congregationDelta->base.size};
    const ApplicationUpdateCallbacks congregationCallbacks{
        [](const auto &, const fs::path &tree, MacBundleIdentity identity) {
            return contents(tree / "identity") == (identity == MacBundleIdentity::Original ? "old" : "new");
        }, [](const auto &) { return true; }};
    const ManagedApplicationUpdateServices congregationServices{congregationCallbacks, [&](const auto &path) { launched = path; return true; }, [] { return true; }};
    CTEST_CHECK(scheduleManagedApplicationUpdate({congregationPrepared, congregation, "com.iisacc.congregation.painter", "5U49ST9XZH",
        ApplicationUpdateUnit::application_bundle, congregationFinal}, congregationServices) == ManagedApplicationUpdateResult::scheduled);
    CTEST_CHECK(run_application_update(launched, congregationCallbacks) == ApplicationUpdateOutcome::applied);
    CTEST_CHECK(!fs::exists(congregation) && contents(congregationFinal / "identity") == "new");
    CTEST_CHECK(contents(apps / "Dreamscapes.app/data") == "keep");
    return 0;
}
