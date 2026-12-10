#include "Society/Environment/ManagedAppImage.h"
#include "CTestSupport.h"

#include <QTemporaryDir>
#include <filesystem>
#include <fstream>

// Exercise the real image codec and exclusive filesystem publication only in
// a test-owned directory. The injected verifier never trusts a real app.
int main(int argc, char **argv) {
    namespace fs = std::filesystem;
    using namespace iisacc::updates::native;
    CTEST_CHECK(argc == 2);
    QTemporaryDir temp(QString::fromLocal8Bit(argv[1]) + "/managed-app-test-XXXXXX");
    CTEST_CHECK(temp.isValid());
    const auto root = fs::canonical(temp.path().toStdString());
    const auto source = root / "source.app";
    const auto staging = root / "private";
    const auto destinationParent = root / "applications";
    const auto newlyPrivate = root / "new-applications";
    CTEST_CHECK(ensurePrivateApplicationDirectory(newlyPrivate));
    CTEST_CHECK((fs::status(newlyPrivate).permissions() & fs::perms::group_all) == fs::perms::none);
    CTEST_CHECK((fs::status(newlyPrivate).permissions() & fs::perms::others_all) == fs::perms::none);
    CTEST_CHECK(ensurePrivateApplicationDirectory(newlyPrivate));
    const auto publicDirectory = root / "shared-applications";
    fs::create_directory(publicDirectory);
    fs::permissions(publicDirectory, fs::perms::owner_all | fs::perms::group_read | fs::perms::group_exec);
    CTEST_CHECK(!ensurePrivateApplicationDirectory(publicDirectory));
    CTEST_CHECK((fs::status(publicDirectory).permissions() & fs::perms::group_read) != fs::perms::none);
    const auto link = root / "applications-link";
    fs::create_directory_symlink(newlyPrivate, link);
    CTEST_CHECK(!ensurePrivateApplicationDirectory(link));
    const auto ordinaryApps = root / "ordinary-applications";
    fs::create_directory(ordinaryApps);
    fs::permissions(ordinaryApps, fs::perms::owner_all | fs::perms::group_read | fs::perms::group_exec |
                                    fs::perms::others_read | fs::perms::others_exec);
    CTEST_CHECK(ensureManagedApplicationDirectory(ordinaryApps));
    CTEST_CHECK(fs::is_directory(ordinaryApps / "iisacc"));
    CTEST_CHECK((fs::status(ordinaryApps / "iisacc").permissions() & fs::perms::group_all) == fs::perms::none);
    fs::permissions(ordinaryApps, fs::perms::owner_all | fs::perms::group_write);
    CTEST_CHECK(!ensureManagedApplicationDirectory(ordinaryApps));
    fs::create_directory(source);
    fs::create_directory(staging);
    fs::create_directory(destinationParent);
    fs::permissions(staging, fs::perms::owner_all);
    fs::permissions(destinationParent, fs::perms::owner_all);
    std::ofstream(source / "content") << "test app content";
    const auto image = root / "app.iiapp";
    const auto identity = snapshot_application(source, image);
    CTEST_CHECK(identity.has_value());
    ManagedAppImageRequest request{image, *identity, staging / "prepared.app", destinationParent / "Test.app"};
    auto verify = [](const fs::path &path) { return fs::is_regular_file(path / "content"); };

    auto wrong = request;
    wrong.identity.sha256 = std::string(64, '0');
    CTEST_CHECK(installManagedAppImage(wrong, verify, [] { return true; }) == ManagedAppImageResult::imageRejected);
    CTEST_CHECK(!fs::exists(request.destination));

    CTEST_CHECK(installManagedAppImage(request, [](const auto &) { return false; }, [] { return true; }) == ManagedAppImageResult::untrusted);
    CTEST_CHECK(!fs::exists(request.destination));
    fs::remove_all(request.stagedApplication);
    CTEST_CHECK(installManagedAppImage(request, verify, [] { return false; }) == ManagedAppImageResult::cancelled);
    CTEST_CHECK(!fs::exists(request.destination));
    fs::remove_all(request.stagedApplication);

    fs::create_directory(request.destination);
    std::ofstream(request.destination / "keep") << "existing";
    CTEST_CHECK(installManagedAppImage(request, verify, [] { return true; }) == ManagedAppImageResult::targetExists);
    CTEST_CHECK(fs::exists(request.destination / "keep"));
    fs::remove_all(request.destination);

    int calls = 0;
    const auto failsAfterPublication = [&](const auto &) { return ++calls == 1; };
    CTEST_CHECK(installManagedAppImage(request, failsAfterPublication, [] { return true; }) == ManagedAppImageResult::untrusted);
    CTEST_CHECK(!fs::exists(request.destination));
    CTEST_CHECK(fs::exists(request.stagedApplication / "content"));
    fs::remove_all(request.stagedApplication);

    calls = 0;
    const auto throwsAfterPublication = [&](const auto &) -> bool {
        if (++calls == 1) return true;
        throw std::runtime_error("simulated verification failure");
    };
    CTEST_CHECK(installManagedAppImage(request, throwsAfterPublication, [] { return true; }) == ManagedAppImageResult::recoveryRequired);
    CTEST_CHECK(fs::exists(request.destination / "content"));
    fs::remove_all(request.destination);

    CTEST_CHECK(installManagedAppImage(request, verify, [] { return true; }) == ManagedAppImageResult::installed);
    CTEST_CHECK(fs::exists(request.destination / "content"));
    CTEST_CHECK(!fs::exists(request.stagedApplication));
    return 0;
}
