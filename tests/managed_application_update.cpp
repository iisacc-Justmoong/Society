#include "Society/Updates/ManagedApplicationUpdate.h"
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
    {
        auto running = acquire_application_lease({*gate, ApplicationLeaseMode::running});
        CTEST_CHECK(running);
        CTEST_CHECK(scheduleManagedApplicationUpdate(request, services) == ManagedApplicationUpdateResult::scheduled);
        CTEST_CHECK(launched == *gate);
        CTEST_CHECK(run_application_update(*gate, callbacks) == ApplicationUpdateOutcome::busy);
        CTEST_CHECK(contents(installed / "identity") == "old");
    }
    CTEST_CHECK(run_application_update(*gate, callbacks) == ApplicationUpdateOutcome::applied);
    CTEST_CHECK(contents(installed / "identity") == "new");
    CTEST_CHECK(acquire_application_lease({*gate, ApplicationLeaseMode::running}));
    return 0;
}
