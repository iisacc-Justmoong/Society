#include "ManagedApplicationWorker.h"
#include "ProductUpdateTargets.h"

#include <iiUpdateManager/ApplicationImage.h>
#include <iiUpdateManager/MacBundleTrust.h>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTemporaryDir>
#include <QThread>
#import <AppKit/AppKit.h>

#include <filesystem>
#include <cerrno>
#include <pwd.h>
#include <signal.h>
#include <unistd.h>
#include <vector>

using namespace iisacc::updates::native;
namespace {
namespace fs = std::filesystem;

QString text(const fs::path &path) { return QString::fromUtf8(path.native().c_str()); }
fs::path path(const QString &value) { return fs::path(value.toUtf8().constData()); }

// The publisher comes from the release-controlled resource in the signed
// Society/Uninstaller bundle, never from the downloaded job or target app.
std::string trustedTeam() {
    QFile catalog(QStringLiteral(":/iisacc/distribution/macos-arm64.json"));
    if (!catalog.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(catalog.readAll()).object().value("developerTeam").toString().toStdString();
}

NSDictionary *bundleInfo(const fs::path &bundle) {
    NSString *file = [NSString stringWithUTF8String:(bundle / "Contents/Info.plist").c_str()];
    NSData *bytes = file ? [NSData dataWithContentsOfFile:file] : nil;
    id object = bytes ? [NSPropertyListSerialization propertyListWithData:bytes options:NSPropertyListImmutable
                                                                    format:nullptr error:nullptr] : nil;
    return [object isKindOfClass:[NSDictionary class]] ? object : nil;
}

fs::path currentBundle() {
    std::error_code error;
    auto executable = fs::canonical(path(QCoreApplication::applicationFilePath()), error);
    if (error || executable.parent_path().filename() != "MacOS" ||
        executable.parent_path().parent_path().filename() != "Contents") return {};
    auto bundle = executable.parent_path().parent_path().parent_path();
    return bundle.extension() == ".app" ? bundle : fs::path{};
}

fs::path accountHome() {
    const auto size = ::sysconf(_SC_GETPW_R_SIZE_MAX);
    std::vector<char> buffer(size > 0 && size < 1024 * 1024 ? static_cast<std::size_t>(size) : 16384);
    passwd record{}, *found = nullptr;
    if (::getpwuid_r(::geteuid(), &record, buffer.data(), buffer.size(), &found) != 0 || !found || !found->pw_dir)
        return {};
    std::error_code error;
    const auto home = fs::canonical(found->pw_dir, error);
    return error ? fs::path{} : home;
}

bool authorized(const ApplicationUpdateJob &job) {
    const auto registered = registeredProductBundleId(job.product);
    if (registered.empty() || registered != job.bundleIdentifier || job.developerTeam != trustedTeam()) return false;
    const auto parent = job.installed.parent_path();
    if (job.product == "society") {
        const auto bundle = currentBundle();
        return !bundle.empty() && parent == bundle.parent_path() && job.installed.filename() == "Society.app";
    }
    const auto home = accountHome();
    if (home.empty() || (parent != home / "Applications" && parent != home / "Applications/iisacc")) return false;
    if (job.product == "dreamscapes") return job.installed.filename() == "Dreamscapes.app";
    if (job.product == "congregation") return job.installed.filename() == "Congregation.app";
    return false;
}

bool verify(const ApplicationUpdateJob &job, const fs::path &bundle, MacBundleIdentity identity) {
    @autoreleasepool {
        if (!authorized(job)) return false;
        const auto &version = identity == MacBundleIdentity::Original ? job.baseVersion : job.targetVersion;
        const auto &expected = identity == MacBundleIdentity::Original ? job.baseImage : job.targetImage;
        if (verify_mac_bundle_trust(bundle, {job.bundleIdentifier, version, job.developerTeam}) != MacBundleTrustResult::Verified)
            return false;
        if (!managedApplicationSupportsGate(bundle)) return false;
        QTemporaryDir scratch(text(job.gateDirectory / ".verify-XXXXXX"));
        if (!scratch.isValid() || !QFile::setPermissions(scratch.path(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner))
            return false;
        const auto image = path(scratch.filePath(QStringLiteral("application.iiapp")));
        const auto actual = snapshot_application(bundle, image);
        return actual && actual->size == expected.size && actual->sha256 == expected.sha256;
    }
}

bool stopped(const ApplicationUpdateJob &job) {
    @autoreleasepool {
        if (!authorized(job)) return false;
        NSString *identifier = [NSString stringWithUTF8String:job.bundleIdentifier.c_str()];
        return identifier && [NSRunningApplication runningApplicationsWithBundleIdentifier:identifier].count == 0;
    }
}

// The independently installed worker must advertise its signed protocol
// before a journal can block app launches. Old uninstallers must never be run.
std::optional<fs::path> verifiedWorker() {
    const auto bundle = currentBundle();
    if (bundle.empty() || bundle.filename() != "Society.app") return {};
    const auto worker = bundle.parent_path() / "Uninstaller.app";
    NSDictionary *info = bundleInfo(worker);
    id capability = info[@"IISaccSocietyUpdateWorker"];
    id rawVersion = info[@"CFBundleShortVersionString"];
    if (![capability isKindOfClass:[NSNumber class]] || [(NSNumber *)capability integerValue] != 1 ||
        ![rawVersion isKindOfClass:[NSString class]]) return {};
    const char *versionBytes = [(NSString *)rawVersion UTF8String];
    if (!versionBytes || verify_mac_bundle_trust(worker, {"com.iisacc.society.uninstaller", versionBytes, trustedTeam()})
                         != MacBundleTrustResult::Verified) return {};
    const auto executable = worker / "Contents/MacOS/Uninstaller";
    std::error_code error;
    if (!fs::is_regular_file(executable, error) || error) return {};
    return executable;
}
}

std::string managedApplicationTrustedTeam() noexcept {
    try { return trustedTeam(); } catch (...) { return {}; }
}

bool managedApplicationSupportsGate(const std::filesystem::path &bundle) noexcept {
    try {
        @autoreleasepool {
            id capability = bundleInfo(bundle)[@"IISaccSocietyUpdateGate"];
            return [capability isKindOfClass:[NSNumber class]] && [(NSNumber *)capability integerValue] == 1;
        }
    } catch (...) { return false; }
}

std::filesystem::path currentSocietyBundle() noexcept {
    try {
        const auto bundle = currentBundle();
        return bundle.filename() == "Society.app" ? bundle : std::filesystem::path{};
    } catch (...) { return {}; }
}

ApplicationUpdateCallbacks managedApplicationCallbacks() { return {verify, stopped}; }

bool managedApplicationWorkerAvailable() noexcept {
    try { @autoreleasepool { return verifiedWorker().has_value(); } } catch (...) { return false; }
}

bool launchManagedApplicationWorker(const std::filesystem::path &gate, bool waitForCallerExit) noexcept {
    try {
        @autoreleasepool {
            const auto executable = verifiedWorker();
            if (!executable || !gate.is_absolute()) return false;
            const auto waitPid = waitForCallerExit ? QCoreApplication::applicationPid() : 0;
            return QProcess::startDetached(text(*executable), {QStringLiteral("--society-update-worker"), text(gate), QString::number(waitPid)},
                                           text(currentBundle().parent_path()));
        }
    } catch (...) { return false; }
}

int runManagedApplicationWorker(const std::filesystem::path &gate, long waitForPid) noexcept {
    try {
        const auto callbacks = managedApplicationCallbacks();
        // Existing cooperative app processes may need time to quit. The gate
        // blocks new launches while this independent worker waits.
        for (int attempt = 0; attempt < 2400; ++attempt) {
            if (waitForPid > 1) {
                if (::kill(static_cast<pid_t>(waitForPid), 0) == 0 || errno == EPERM) {
                    QThread::msleep(250);
                    continue;
                }
                if (errno != ESRCH) return 1;
                waitForPid = 0;
            }
            const auto result = run_application_update(gate, callbacks);
            if (result == ApplicationUpdateOutcome::applied || result == ApplicationUpdateOutcome::no_job) return 0;
            if (result != ApplicationUpdateOutcome::busy && result != ApplicationUpdateOutcome::waiting_for_exit) return 1;
            QThread::msleep(250);
        }
    } catch (...) {}
    return 1;
}
