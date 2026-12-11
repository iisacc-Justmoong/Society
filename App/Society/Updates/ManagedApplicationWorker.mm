#include "ManagedApplicationWorker.h"
#include "ManagedWorkerLoop.h"
#include "ProductUpdateTargets.h"
#include "Uninstaller/UninstallProcessPlatform.h"
#include "Uninstaller/UninstallProcessSelection.h"
#include "Shared/SocietyShutdownChannel.h"

#include <iiUpdateManager/ApplicationImage.h>
#include <iiUpdateManager/MacBundleTrust.h>
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QThread>
#import <AppKit/AppKit.h>

#include <filesystem>
#include <libproc.h>
#include <cerrno>
#include <pwd.h>
#include <signal.h>
#include <sys/proc_info.h>
#include <sys/stat.h>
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
bool capability(NSDictionary *info, NSString *key, NSInteger expected) {
    id value = info[key];
    return [value isKindOfClass:[NSNumber class]] && [(NSNumber *)value integerValue] == expected;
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
        if (job.unit == ApplicationUpdateUnit::product_directory) {
            const auto root = bundle.parent_path();
            std::error_code error;
            const auto marker = fs::symlink_status(root / ".iisdkbuilder-package", error);
            return !bundle.empty() && root.filename() == "Society" && root == job.installed &&
                !error && fs::is_regular_file(marker) && !fs::is_symlink(marker);
        }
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
        if (job.unit == ApplicationUpdateUnit::product_directory) {
            for (const auto &[name, identifier] : {
                    std::pair{"Society.app", "com.iisacc.society"},
                    std::pair{"Daemon.app", "com.iisacc.society.daemon"},
                    std::pair{"Uninstaller.app", "com.iisacc.society.uninstaller"}}) {
                if (verify_mac_bundle_trust(bundle / name, {identifier, version, job.developerTeam}) != MacBundleTrustResult::Verified)
                    return false;
            }
            NSDictionary *mainInfo = bundleInfo(bundle / "Society.app");
            NSDictionary *daemonInfo = bundleInfo(bundle / "Daemon.app");
            NSDictionary *workerInfo = bundleInfo(bundle / "Uninstaller.app");
            if (!capability(mainInfo, @"IISaccSocietyUpdateGate", 1) ||
                !capability(mainInfo, @"IISaccSocietyPackageGate", 2) ||
                !capability(daemonInfo, @"IISaccSocietyPackageGate", 2) ||
                !capability(workerInfo, @"IISaccSocietyUpdateWorker", 1) ||
                !capability(workerInfo, @"IISaccSocietyPackageWorker", 2)) return false;
        } else {
            if (verify_mac_bundle_trust(bundle, {job.bundleIdentifier, version, job.developerTeam}) != MacBundleTrustResult::Verified)
                return false;
            if (!managedApplicationSupportsGate(bundle)) return false;
        }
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
        if (job.unit == ApplicationUpdateUnit::product_directory) {
            const std::vector<fs::path> allowed{
                job.installed / "Society.app/Contents/MacOS/Society",
                job.installed / "Society.app/Contents/MacOS/SocietyDaemon",
                job.installed / "Society.app/Contents/MacOS/SocietyContainerDaemon",
                job.installed / "Society.app/Contents/MacOS/SocietyContainerDaemon.real",
                job.installed / "Society.app/Contents/MacOS/SocietyModelChooser",
                job.installed / "Society.app/Contents/MacOS/SocietyModelCalibrator",
                job.installed / "Society.app/Contents/MacOS/SocietyNativeFiles",
                job.installed / "Society.app/Contents/MacOS/society-cli",
                job.installed / "Daemon.app/Contents/MacOS/Daemon",
                job.installed / "Uninstaller.app/Contents/MacOS/Uninstaller"};
            const auto snapshot = society::uninstall::observeSocietyProcesses(allowed);
            if (!snapshot.ok) return false;
            const auto selected = society::uninstall::selectSocietyProcesses(allowed, snapshot.processes, ::getpid());
            return selected.ok && selected.processes.empty();
        }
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
    id productCapability = info[@"IISaccSocietyPackageWorker"];
    const bool completeProduct = !currentSocietyProductDirectory().empty();
    if (![capability isKindOfClass:[NSNumber class]] || [(NSNumber *)capability integerValue] != 1 ||
        (completeProduct && (![productCapability isKindOfClass:[NSNumber class]] || [(NSNumber *)productCapability integerValue] != 2)) ||
        ![rawVersion isKindOfClass:[NSString class]]) return {};
    const char *versionBytes = [(NSString *)rawVersion UTF8String];
    if (!versionBytes || verify_mac_bundle_trust(worker, {"com.iisacc.society.uninstaller", versionBytes, trustedTeam()})
                         != MacBundleTrustResult::Verified) return {};
    const auto executable = worker / "Contents/MacOS/Uninstaller";
    std::error_code error;
    if (!fs::is_regular_file(executable, error) || error) return {};
    return executable;
}

// Ask only this installation's daemon to stop through its existing same-user
// shutdown channel. The worker never signals unrelated Society installations.
bool requestProductDaemonStop(const fs::path &gate) {
    const auto root = currentSocietyProductDirectory();
    if (root.empty() || gate != root.parent_path() / ".iisacc-update/society") return true;
    const std::vector<fs::path> allowed{
        root / "Daemon.app/Contents/MacOS/Daemon",
        root / "Society.app/Contents/MacOS/SocietyDaemon",
        root / "Society.app/Contents/MacOS/SocietyContainerDaemon.real"};
    const auto snapshot = society::uninstall::observeSocietyProcesses(allowed);
    if (!snapshot.ok) return false;
    const auto selected = society::uninstall::selectSocietyProcesses(allowed, snapshot.processes, ::getpid());
    if (!selected.ok) return false;
    const auto lifecycle = QDir(QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation))
        .filePath(QStringLiteral("iisacc/society-lifecycle"));
    for (const auto &process : selected.processes) {
        if (process.executable.filename() == "SocietyContainerDaemon.real") {
            // The SDK monitor handles SIGTERM and owns an inherited update
            // lease. Recheck its identity before requesting graceful exit.
            char actual[PROC_PIDPATHINFO_MAXSIZE]{};
            struct proc_bsdinfo info{};
            const auto pid = static_cast<pid_t>(process.pid);
            if (::proc_pidinfo(pid, PROC_PIDTBSDINFO, 0, &info, sizeof(info)) != sizeof(info) ||
                info.pbi_uid != ::geteuid() || ::proc_pidpath(pid, actual, sizeof(actual)) <= 0 ||
                fs::path(actual).lexically_normal() != process.executable) {
                if (::kill(pid, 0) != 0 && errno == ESRCH) continue;
                return false;
            }
            if (::kill(pid, SIGTERM) != 0 && errno != ESRCH) return false;
        } else if (!society::uninstall::requestSocietyShutdown(lifecycle, process.pid).ok) return false;
    }
    return true;
}
}

std::string managedApplicationTrustedTeam() noexcept {
    try { return trustedTeam(); } catch (...) { return {}; }
}

bool managedApplicationSupportsGate(const std::filesystem::path &bundle) noexcept {
    try {
        @autoreleasepool {
            id capability = bundleInfo(bundle)[@"IISaccSocietyUpdateGate"];
            return [capability isKindOfClass:[NSNumber class]] &&
                ([(NSNumber *)capability integerValue] == 1 || [(NSNumber *)capability integerValue] == 2);
        }
    } catch (...) { return false; }
}

std::filesystem::path currentSocietyBundle() noexcept {
    try {
        const auto bundle = currentBundle();
        return bundle.filename() == "Society.app" ? bundle : std::filesystem::path{};
    } catch (...) { return {}; }
}

std::filesystem::path currentSocietyProductDirectory() noexcept {
    try {
        const auto bundle = currentBundle();
        const auto root = bundle.parent_path();
        if (bundle.empty() || root.filename() != "Society") return {};
        std::error_code error;
        const auto marker = fs::symlink_status(root / ".iisdkbuilder-package", error);
        if (error || !fs::is_regular_file(marker) || fs::is_symlink(marker) ||
            fs::canonical(root.parent_path(), error) != root.parent_path() || error) return {};
        struct stat parent{};
        if (::lstat(root.parent_path().c_str(), &parent) != 0 || !S_ISDIR(parent.st_mode) ||
            parent.st_uid != ::geteuid() || (parent.st_mode & 0077) != 0) return {};
        return root;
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
        const ManagedWorkerLoopServices services{
            [&] { return requestProductDaemonStop(gate); },
            [](long pid) -> std::optional<bool> {
                if (::kill(static_cast<pid_t>(pid), 0) == 0 || errno == EPERM) return true;
                if (errno == ESRCH) return false;
                return std::nullopt;
            },
            [&] { return run_application_update(gate, callbacks); },
            [] { QThread::msleep(250); }};
        // New launches remain blocked by the external gate. An unconfirmed
        // stop or process state must leave the durable transaction intact.
        const auto result = runManagedWorkerLoop(waitForPid, 2400, services);
        if (result == ManagedWorkerLoopResult::completed) return 0;
        qWarning() << "Society update worker stopped without applying the transaction; reason"
                   << static_cast<int>(result) << "gate" << text(gate);
    } catch (...) {
        qWarning() << "Society update worker failed before processing the transaction; gate" << text(gate);
    }
    return 1;
}
