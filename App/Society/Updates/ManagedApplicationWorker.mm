#include "ManagedApplicationWorker.h"
#include "ManagedRestartProcessSelection.h"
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

#include <algorithm>
#include <filesystem>
#include <libproc.h>
#include <cerrno>
#include <pwd.h>
#include <set>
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

// Product-directory updates accept either historical or current naming, but
// never guess when both names exist or a candidate is a symbolic link.
fs::path societyBundleIn(const fs::path &root) {
    fs::path result;
    for (const auto *name : {"iisacc Society.app", "Society.app"}) {
        std::error_code error;
        const auto status = fs::symlink_status(root / name, error);
        if (error == std::errc::no_such_file_or_directory) continue;
        if (error) return {};
        if (status.type() == fs::file_type::not_found) continue;
        if (fs::is_symlink(status) || !fs::is_directory(status) || !result.empty()) return {};
        result = root / name;
    }
    return result;
}

bool societyBundleName(const fs::path &name) {
    return name == "Society.app" || name == "iisacc Society.app";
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
    if (!job.finalInstalled.empty() &&
        (job.product != "congregation" || job.unit != ApplicationUpdateUnit::application_bundle ||
         job.installed.filename() != "Congregation.app" ||
         job.finalInstalled != parent / "iisacc Congregation.app")) return false;
    if (job.product == "society") {
        const auto bundle = currentBundle();
        if (job.unit == ApplicationUpdateUnit::product_directory) {
            const auto root = bundle.parent_path();
            std::error_code error;
            const auto marker = fs::symlink_status(root / ".iisdkbuilder-package", error);
            // After an atomic exchange the running worker may reside in the
            // retained old tree. Both journal-bound sibling roots belong to
            // this transaction; unrelated installations are never accepted.
            return !bundle.empty() && job.installed.filename() == "Society" &&
                (root == job.installed || root == job.staged) &&
                !error && fs::is_regular_file(marker) && !fs::is_symlink(marker);
        }
        return !bundle.empty() && parent == bundle.parent_path() && societyBundleName(job.installed.filename());
    }
    const auto home = accountHome();
    if (home.empty() || (parent != home / "Applications" && parent != home / "Applications/iisacc")) return false;
    if (job.product == "dreamscapes") return job.installed.filename() == "Dreamscapes.app" || job.installed.filename() == "iisacc Dreamscapes.app";
    if (job.product == "congregation") return job.installed.filename() == "Congregation.app" || job.installed.filename() == "iisacc Congregation.app";
    return false;
}

bool verify(const ApplicationUpdateJob &job, const fs::path &bundle, MacBundleIdentity identity) {
    @autoreleasepool {
        if (!authorized(job)) return false;
        const auto &version = identity == MacBundleIdentity::Original ? job.baseVersion : job.targetVersion;
        const auto &expected = identity == MacBundleIdentity::Original ? job.baseImage : job.targetImage;
        if (job.unit == ApplicationUpdateUnit::product_directory) {
            const auto mainBundle = societyBundleIn(bundle);
            if (mainBundle.empty() || verify_mac_bundle_trust(mainBundle, {"com.iisacc.society", version, job.developerTeam}) != MacBundleTrustResult::Verified)
                return false;
            for (const auto &[name, identifier] : {
                    std::pair{"Daemon.app", "com.iisacc.society.daemon"},
                    std::pair{"Uninstaller.app", "com.iisacc.society.uninstaller"}}) {
                if (verify_mac_bundle_trust(bundle / name, {identifier, version, job.developerTeam}) != MacBundleTrustResult::Verified)
                    return false;
            }
            NSDictionary *mainInfo = bundleInfo(mainBundle);
            NSDictionary *daemonInfo = bundleInfo(bundle / "Daemon.app");
            NSDictionary *workerInfo = bundleInfo(bundle / "Uninstaller.app");
            if (!capability(mainInfo, @"IISaccSocietyUpdateGate", 1) ||
                !capability(mainInfo, @"IISaccSocietyPackageGate", 2) ||
                !capability(daemonInfo, @"IISaccSocietyPackageGate", 2) ||
                !capability(workerInfo, @"IISaccSocietyUpdateWorker", 1) ||
                !capability(workerInfo, @"IISaccSocietyPackageWorker", 2) ||
                (identity == MacBundleIdentity::Prepared && !capability(workerInfo, @"IISaccSocietyRestartWorker", 1))) return false;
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

// Locate exactly one real installation, including a previously committed
// name migration. The SDK journal, not a process command line, owns the paths.
std::optional<fs::path> activeInstallation(const ApplicationUpdateJob &job) {
    std::optional<fs::path> result;
    for (const auto &candidate : {job.installed, job.finalInstalled}) {
        if (candidate.empty()) continue;
        std::error_code error;
        const auto status = fs::symlink_status(candidate, error);
        if (error == std::errc::no_such_file_or_directory) continue;
        if (error) return {};
        if (status.type() == fs::file_type::not_found) continue;
        if (fs::is_symlink(status) || !fs::is_directory(status) || result) return {};
        const auto canonical = fs::canonical(candidate, error);
        if (error || canonical != candidate) return {};
        result = candidate;
    }
    return result;
}

// The product directory itself is never launched; its one authenticated main
// bundle is the relaunch target. Ambiguous names are rejected by societyBundleIn.
std::optional<fs::path> applicationBundle(const ApplicationUpdateJob &job, const fs::path &installation) {
    const auto app = job.unit == ApplicationUpdateUnit::product_directory ? societyBundleIn(installation) : installation;
    std::error_code error;
    if (app.empty() || app.extension() != ".app" || fs::canonical(app, error) != app || error) return {};
    return app;
}

// Observe only instances with the registered bundle identifier. Path and UID
// are OS-derived and rechecked before any request; uninspectable target
// processes fail closed rather than authorizing a cross-installation stop.
std::optional<std::vector<long>> runningApplications(const std::string &bundleIdentifier, const fs::path &bundle) {
    NSString *identifier = [NSString stringWithUTF8String:bundleIdentifier.c_str()];
    if (!identifier) return {};
    std::vector<ManagedRestartProcess> observed;
    for (NSRunningApplication *application in [NSRunningApplication runningApplicationsWithBundleIdentifier:identifier]) {
        if (application.terminated) continue;
        const long pid = application.processIdentifier;
        NSURL *url = application.bundleURL;
        const char *raw = url.fileSystemRepresentation;
        std::error_code error;
        const auto resolved = raw ? fs::canonical(fs::path(raw), error) : fs::path{};
        struct proc_bsdinfo info{};
        const auto bytes = pid > 1 ? ::proc_pidinfo(static_cast<pid_t>(pid), PROC_PIDTBSDINFO, 0, &info, sizeof(info)) : 0;
        const std::optional<bool> owner = bytes == sizeof(info) ? std::optional<bool>{info.pbi_uid == ::geteuid()} : std::nullopt;
        if (application.terminated) continue;
        observed.push_back({pid, error ? fs::path{} : resolved, owner});
    }
    return selectManagedRestartProcesses(bundle, observed, static_cast<long>(::getpid()));
}

std::optional<std::vector<long>> runningApplications(const ApplicationUpdateJob &job, const fs::path &bundle) {
    return runningApplications(job.bundleIdentifier, bundle);
}

// Ask the exact, same-user installation to quit. Requests accepted by the OS
// are not repeated while an app handles unsaved-document prompts; the gate
// still waits for actual process exit before any exchange.
bool requestApplicationStop(const std::string &bundleIdentifier, const fs::path &bundle, std::set<long> &requested) {
    const auto selected = runningApplications(bundleIdentifier, bundle);
    if (!selected) return false;
    for (const auto pid : *selected) {
        if (requested.contains(pid)) continue;
        NSRunningApplication *application = [NSRunningApplication runningApplicationWithProcessIdentifier:static_cast<pid_t>(pid)];
        if (!application || application.terminated) continue;
        // Re-observe immediately before signalling to guard PID reuse and
        // replacement of the process between the snapshot and the request.
        const auto current = runningApplications(bundleIdentifier, bundle);
        if (!current) return false;
        if (std::find(current->begin(), current->end(), pid) == current->end()) continue;
        if (![application terminate]) return false;
        requested.insert(pid);
    }
    return true;
}

bool requestApplicationStop(const ApplicationUpdateJob &job, std::set<long> &requested) {
    const auto installation = activeInstallation(job);
    const auto bundle = installation ? applicationBundle(job, *installation) : std::nullopt;
    return bundle && requestApplicationStop(job.bundleIdentifier, *bundle, requested);
}

bool sameJob(const ApplicationUpdateJob &a, const ApplicationUpdateJob &b) {
    return a.gateDirectory == b.gateDirectory && a.installed == b.installed && a.staged == b.staged &&
        a.product == b.product && a.bundleIdentifier == b.bundleIdentifier && a.developerTeam == b.developerTeam &&
        a.baseVersion == b.baseVersion && a.targetVersion == b.targetVersion &&
        a.baseImage.size == b.baseImage.size && a.baseImage.sha256 == b.baseImage.sha256 &&
        a.targetImage.size == b.targetImage.size && a.targetImage.sha256 == b.targetImage.sha256 &&
        a.unit == b.unit && a.finalInstalled == b.finalInstalled;
}

// The transaction has already released its leases when this runs. Check the
// installed identity again and wait for Launch Services to accept the exact
// bundle; never launch a staged or unverified tree.
bool relaunchApplication(const ApplicationUpdateJob &job, ApplicationUpdateOutcome outcome) {
    const auto identity = outcome == ApplicationUpdateOutcome::applied ? MacBundleIdentity::Prepared : MacBundleIdentity::Original;
    if (outcome != ApplicationUpdateOutcome::applied && outcome != ApplicationUpdateOutcome::rolled_back) return false;
    const auto installation = activeInstallation(job);
    if (!installation || !verify(job, *installation, identity)) return false;
    const auto bundle = applicationBundle(job, *installation);
    if (!bundle) return false;
    const auto existing = runningApplications(job, *bundle);
    if (!existing) return false;
    if (!existing->empty()) return true;
    QProcess open;
    open.setProcessChannelMode(QProcess::ForwardedErrorChannel);
    // A different installation can share this bundle identifier. Having
    // already checked the exact target, require a fresh instance so Launch
    // Services cannot merely activate the other installation instead.
    open.start(QStringLiteral("/usr/bin/open"), {QStringLiteral("-n"), QStringLiteral("-a"), text(*bundle)});
    return open.waitForStarted(5000) && open.waitForFinished(30000) &&
        open.exitStatus() == QProcess::NormalExit && open.exitCode() == 0;
}

bool stopped(const ApplicationUpdateJob &job) {
    @autoreleasepool {
        if (!authorized(job)) return false;
        if (job.unit == ApplicationUpdateUnit::product_directory) {
            const auto mainBundle = societyBundleIn(job.installed);
            if (mainBundle.empty()) return false;
            const std::vector<fs::path> allowed{
                mainBundle / "Contents/MacOS/Society",
                mainBundle / "Contents/MacOS/SocietyDaemon",
                mainBundle / "Contents/MacOS/SocietyContainerDaemon",
                mainBundle / "Contents/MacOS/SocietyContainerDaemon.real",
                mainBundle / "Contents/MacOS/SocietyModelChooser",
                mainBundle / "Contents/MacOS/SocietyModelCalibrator",
                mainBundle / "Contents/MacOS/SocietyNativeFiles",
                mainBundle / "Contents/MacOS/society-cli",
                job.installed / "Daemon.app/Contents/MacOS/Daemon",
                job.installed / "Uninstaller.app/Contents/MacOS/Uninstaller"};
            const auto snapshot = society::uninstall::observeSocietyProcesses(allowed);
            if (!snapshot.ok) return false;
            const auto selected = society::uninstall::selectSocietyProcesses(allowed, snapshot.processes, ::getpid());
            return selected.ok && selected.processes.empty();
        }
        const auto installation = activeInstallation(job);
        const auto bundle = installation ? applicationBundle(job, *installation) : std::nullopt;
        const auto running = bundle ? runningApplications(job, *bundle) : std::nullopt;
        return running && running->empty();
    }
}

// The independently installed worker must advertise its signed protocol
// before a journal can block app launches. Old uninstallers must never be run.
std::optional<fs::path> verifiedWorker() {
    const auto bundle = currentBundle();
    if (bundle.empty() || !societyBundleName(bundle.filename())) return {};
    const auto worker = bundle.parent_path() / "Uninstaller.app";
    NSDictionary *info = bundleInfo(worker);
    id capability = info[@"IISaccSocietyUpdateWorker"];
    id restartCapability = info[@"IISaccSocietyRestartWorker"];
    id rawVersion = info[@"CFBundleShortVersionString"];
    id productCapability = info[@"IISaccSocietyPackageWorker"];
    const bool completeProduct = !currentSocietyProductDirectory().empty();
    if (![capability isKindOfClass:[NSNumber class]] || [(NSNumber *)capability integerValue] != 1 ||
        ![restartCapability isKindOfClass:[NSNumber class]] || [(NSNumber *)restartCapability integerValue] != 1 ||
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
    const auto mainBundle = societyBundleIn(root);
    if (mainBundle.empty()) return false;
    const std::vector<fs::path> allowed{
        root / "Daemon.app/Contents/MacOS/Daemon",
        mainBundle / "Contents/MacOS/SocietyDaemon",
        mainBundle / "Contents/MacOS/SocietyContainerDaemon.real"};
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

std::optional<bool> managedApplicationIsRunning(const std::filesystem::path &bundle,
                                                const std::string &bundleIdentifier) noexcept {
    try {
        @autoreleasepool {
            const auto running = runningApplications(bundleIdentifier, bundle);
            if (!running) return std::nullopt;
            return !running->empty();
        }
    } catch (...) { return std::nullopt; }
}

bool requestManagedApplicationStop(const std::filesystem::path &bundle,
                                   const std::string &bundleIdentifier) noexcept {
    try {
        @autoreleasepool {
            std::set<long> requested;
            if (!requestApplicationStop(bundleIdentifier, bundle, requested)) return false;
            // A save prompt may delay termination. Wait on the removal worker,
            // never force quit, and never request a second quit for new PIDs.
            for (int remaining = 240; remaining > 0; --remaining) {
                const auto running = runningApplications(bundleIdentifier, bundle);
                if (!running) return false;
                if (running->empty()) return true;
                QThread::msleep(250);
            }
            const auto running = runningApplications(bundleIdentifier, bundle);
            return running && running->empty();
        }
    } catch (...) { return false; }
}

std::filesystem::path currentSocietyBundle() noexcept {
    try {
        const auto bundle = currentBundle();
        return societyBundleName(bundle.filename()) ? bundle : std::filesystem::path{};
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
        std::optional<ApplicationUpdateJob> activeJob;
        std::set<long> requested;
        bool invalidJob = false;
        const auto prepareApplications = [&](const ApplicationUpdateJob &job) {
            @autoreleasepool {
                if (!activeJob) {
                    const auto installation = activeInstallation(job);
                    if (job.gateDirectory != gate || !authorized(job) || !installation ||
                        (!verify(job, *installation, MacBundleIdentity::Original) &&
                         !verify(job, *installation, MacBundleIdentity::Prepared))) {
                        invalidJob = true;
                        return false;
                    }
                    activeJob = job;
                } else if (!sameJob(*activeJob, job)) {
                    invalidJob = true;
                    return false;
                }
                return requestProductDaemonStop(gate) && requestApplicationStop(job, requested);
            }
        };
        const ManagedWorkerLoopServices services{
            [] { return true; },
            [](long pid) -> std::optional<bool> {
                if (::kill(static_cast<pid_t>(pid), 0) == 0 || errno == EPERM) return true;
                if (errno == ESRCH) return false;
                return std::nullopt;
            },
            [&] {
                const auto outcome = run_application_update(gate, callbacks, prepareApplications);
                return invalidJob ? ApplicationUpdateOutcome::rejected : outcome;
            },
            [] { QThread::msleep(250); },
            [&](ApplicationUpdateOutcome outcome) {
                @autoreleasepool { return activeJob && relaunchApplication(*activeJob, outcome); }
            }};
        // New launches remain blocked by the external gate. An unconfirmed
        // stop or process state must leave the durable transaction intact.
        const auto result = runManagedWorkerLoop(waitForPid, 2400, services);
        if (result == ManagedWorkerLoopResult::completed || result == ManagedWorkerLoopResult::no_job) return 0;
        if (result == ManagedWorkerLoopResult::relaunch_failed) {
            qWarning() << "The verified update finished, but its application could not be reopened; gate" << text(gate);
            return 1;
        }
        qWarning() << "Society update worker did not complete the transaction; reason"
                   << static_cast<int>(result) << "gate" << text(gate);
    } catch (...) {
        qWarning() << "Society update worker failed before processing the transaction; gate" << text(gate);
    }
    return 1;
}
