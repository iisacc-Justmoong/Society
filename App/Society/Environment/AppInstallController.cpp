#include "AppInstallController.h"
#include "InstallArtifact.h"
#include "InstallTransfer.h"
#include "InstallWorkflow.h"
#include "ManagedPackageInstall.h"
#include "ManagedPackagePolicy.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QPromise>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTemporaryDir>
#include <QUrl>
#include <QVersionNumber>
#include <QtConcurrentRun>
#include <utility>

#if defined(SOCIETY_NATIVE_INSTALLER_AVAILABLE)
#include <iiNetwork/Http.h>
#include <iiSDKCore/Process/Process.h>
#include <iiUpdateManager/NativeInstaller.h>
#include <iiSDKCore/Runtime/EventLoop.h>
#include <chrono>
#include <filesystem>
#endif

namespace {
#if defined(SOCIETY_NATIVE_INSTALLER_AVAILABLE)
// These paths are the exact destinations observed by the existing catalogue.
// Refuse even an incomplete bundle so a first install cannot silently become
// an update of a running or partially installed application.
bool targetPresent(const QString &name) {
    for (const auto &base : {QStringLiteral("/Applications"), QDir::homePath() + QStringLiteral("/Applications")}) {
        const QFileInfo candidate(base + QLatin1Char('/') + name + QStringLiteral(".app"));
        if (candidate.exists() || candidate.isSymLink()) return true;
    }
    return false;
}

// Match the catalogue's installed-app observation. The caller has already
// validated the product name; no executable is started by this check.
bool targetInstalled(const QString &name) {
    for (const auto &base : {QStringLiteral("/Applications"), QDir::homePath() + QStringLiteral("/Applications")}) {
        const QFileInfo executable(base + QLatin1Char('/') + name + QStringLiteral(".app/Contents/MacOS/") + name);
        if (executable.isFile()) return true;
    }
    return false;
}

// Expand metadata only after the package has passed hash, signer and product
// checks. The caller supplies both paths; the private temporary directory is
// destroyed after inspection and no package script or installer is run here.
QString managedPackagePolicy(const QString &cache, const QString &package, const QString &name) {
    QTemporaryDir directory(cache + QStringLiteral("/society-policy-XXXXXX"));
    if (!directory.isValid() || !QFile::setPermissions(directory.path(),
            QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner))
        return QObject::tr("A private package inspection directory could not be created.");
    const auto expanded = directory.filePath(QStringLiteral("expanded"));
    ii::process::Launch launch;
    launch.arguments = {"/usr/sbin/pkgutil", "--expand", package.toStdString(), expanded.toStdString()};
    launch.inherit_environment = false;
    launch.environment.emplace("PATH", "/usr/bin:/bin:/usr/sbin:/sbin");
    launch.input = ii::process::Input::closed;
    launch.output = ii::process::Output::discard;
    launch.error = ii::process::ErrorOutput::discard;
    auto process = ii::process::Process::start(launch);
    if (!process) return QObject::tr("The package could not be inspected.");
    ii::process::CommunicationOptions options;
    options.deadline = ii::core::Deadline::after(std::chrono::minutes(2));
    const auto result = process->communicate({}, options);
    if (!result || result->exit.reason != ii::process::ExitReason::exited || result->exit.code != 0)
        return QObject::tr("The package could not be inspected.");
    if (const auto error = validateManagedPackageLayout(expanded); !error.isEmpty()) return error;
    launch.arguments = {"/usr/sbin/pkgutil", "--payload-files", package.toStdString()};
    launch.output = ii::process::Output::pipe;
    auto listing = ii::process::Process::start(launch);
    if (!listing) return QObject::tr("The package payload could not be inspected.");
    ii::process::CommunicationOptions listingOptions;
    listingOptions.deadline = ii::core::Deadline::after(std::chrono::minutes(2));
    listingOptions.output_limit = 8 * 1024 * 1024;
    const auto contents = listing->communicate({}, listingOptions);
    if (!contents || contents->exit.reason != ii::process::ExitReason::exited || contents->exit.code != 0 ||
        contents->output_truncated) return QObject::tr("The package payload could not be inspected.");
    const auto &bytes = contents->output;
    const QByteArray payload(bytes.empty() ? "" : reinterpret_cast<const char *>(bytes.data()), static_cast<qsizetype>(bytes.size()));
    return validateManagedPayloadListing(payload, name) ? QString{}
        : QObject::tr("This release contains files outside the selected app.");
}

// Execute on the controller's worker. The validated catalogue value and promise
// are owned for the call. The private staging directory survives until the
// system package engine returns, then is removed for success or failure.
AppsInstallOutcome install(const QVariantMap &release, QPromise<AppsInstallOutcome> &promise) {
    const auto name = release.value("name").toString();
    const auto id = release.value("id").toString();
    const auto version = release.value("version").toString();
    const auto url = release.value("url").toUrl();
    const auto expectedSize = release.value("sizeBytes").toLongLong();
    const auto expectedHash = release.value("sha256").toByteArray();
    const auto minimum = QVersionNumber::fromString(release.value("minimumSystemVersion").toString());
    const auto current = QVersionNumber::fromString(QSysInfo::productVersion());
    const QRegularExpression idPattern(QStringLiteral("^[a-z][a-z0-9-]{0,63}$"));
    const QRegularExpression namePattern(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9 ._-]{0,127}$"));
    const QRegularExpression versionPattern(QStringLiteral("^(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)$"));
    const QRegularExpression pathPattern(QStringLiteral("^/archive/%1/macos-arm64/%2/[A-Za-z0-9][A-Za-z0-9._-]*\\.pkg$")
        .arg(QRegularExpression::escape(id), QRegularExpression::escape(version)));
    if (!idPattern.match(id).hasMatch() || !namePattern.match(name).hasMatch() ||
        !url.isValid() || url.scheme() != QLatin1String("https") || url.host() != QLatin1String("downloads.iisacc.com") ||
        url.port() != -1 || !url.userInfo().isEmpty() || url.hasQuery() || url.hasFragment() ||
        !versionPattern.match(version).hasMatch() || !pathPattern.match(url.path(QUrl::FullyEncoded)).hasMatch() ||
        expectedSize <= 0 || expectedSize > 1024ll * 1024 * 1024 || minimum.isNull() || current.isNull())
        return {QObject::tr("The release information is invalid.")};
    if (QVersionNumber::compare(current, minimum) < 0) return {QObject::tr("This app requires macOS %1 or later.").arg(minimum.toString())};
    if (targetPresent(name)) return {QObject::tr("The app is already present. Refresh the catalogue before continuing.")};
    const auto cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (cache.isEmpty() || !QDir().mkpath(cache)) return {QObject::tr("The installer cache is unavailable.")};
    QTemporaryDir directory(cache + QStringLiteral("/society-install-XXXXXX"));
    if (!directory.isValid() || !QFile::setPermissions(directory.path(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner))
        return {QObject::tr("A private installer directory could not be created.")};
    const auto path = directory.filePath(QStringLiteral("installer.pkg"));
    QSaveFile file(path); file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly) || !file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner))
        return {QObject::tr("The installer file could not be created.")};
    const auto packagePath = std::filesystem::path(path.toUtf8().constData());
    // 0..99 are transfer progress; 100 and 101 identify verification and
    // installation without deriving a stage from translated display text.
    promise.setProgressRange(0, 101);
    FirstInstallPorts ports;
    ports.targetPresent = [&] { return targetPresent(name); };
    ports.downloadAndCheck = [&]() -> QString {
        if (promise.isCanceled()) return QObject::tr("Installation was cancelled.");
        promise.setProgressValueAndText(0, QObject::tr("Downloading %1…").arg(name));
        ii::runtime::EventLoop loop;
        ii::network::Http client(loop);
        InstallerTransferRequest request;
        request.url = url.toString(QUrl::FullyEncoded).toStdString();
        request.expectedBytes = static_cast<std::uint64_t>(expectedSize);
        request.cancelled = [&] { return promise.isCanceled(); };
        request.consume = [&](std::string_view bytes) {
            const auto size = static_cast<qint64>(bytes.size());
            return file.write(bytes.data(), size) == size;
        };
        request.progress = [&](std::uint64_t received, std::uint64_t total) {
            promise.setProgressValueAndText(int(received * 99 / total), QObject::tr("Downloading %1…").arg(name));
        };
        const auto transfer = runInstallerTransfer(loop, client, request);
        if (transfer.error == InstallerTransferError::cancelled) return QObject::tr("Installation was cancelled.");
        if (transfer.error == InstallerTransferError::startFailed)
            return transfer.detail.empty() ? QObject::tr("The download could not be started.")
                : QObject::tr("The download could not be started: %1").arg(QString::fromStdString(transfer.detail));
        if (transfer.error != InstallerTransferError::none)
            return QObject::tr("The installer download failed or was incomplete.");
        if (!file.commit()) return QObject::tr("The downloaded installer could not be saved.");
        promise.setProgressValueAndText(100, QObject::tr("Verifying %1…").arg(name));
        QFile stored(path);
        if (!stored.open(QIODevice::ReadOnly) || !verifyInstallArtifact(stored, expectedSize, expectedHash))
            return QObject::tr("The downloaded installer did not match its release checksum.");
        return {};
    };
    ports.verifyIdentity = [&]() -> QString {
        if (promise.isCanceled()) return QObject::tr("Installation was cancelled.");
        ii::runtime::EventLoop loop;
        iisacc::updates::native::Installer verifier(loop);
        bool complete = false, okay = false;
        QString failure;
        verifier.verify(packagePath, id.toStdString(), version.toStdString(), [&](bool valid, std::string detail) {
            okay = valid; failure = QString::fromStdString(detail); complete = true; loop.request_stop();
        });
        if (!complete) loop.run();
        if (!okay) return failure.isEmpty() ? QObject::tr("The installer identity could not be verified.") : failure;
        if (promise.isCanceled()) return QObject::tr("Installation was cancelled.");
        return managedPackagePolicy(cache, path, name);
    };
    bool authorizationCancelled = false;
    ports.handoff = [&]() -> QString {
        if (promise.isCanceled()) return QObject::tr("Installation was cancelled.");
        promise.setProgressValueAndText(101, QObject::tr("Installing %1…").arg(name));
        const ManagedPackageRequest request{
            path.toStdString(), expectedHash.toStdString(), static_cast<std::uint64_t>(expectedSize),
            (QStringLiteral("/Applications/") + name + QStringLiteral(".app")).toStdString(),
            (QDir::homePath() + QStringLiteral("/Applications/") + name + QStringLiteral(".app")).toStdString()};
        const auto outcome = runManagedPackageInstall(request, executeManagedPackageProcess);
        if (outcome.status == ManagedPackageStatus::cancelled) {
            authorizationCancelled = true;
            return QObject::tr("Installation was cancelled.");
        }
        return outcome.status == ManagedPackageStatus::installed ? QString{}
            : QObject::tr("Installation could not be completed. Check administrator authorization and whether the app already exists.");
    };
    ports.confirmInstalled = [&] { return targetInstalled(name); };
    const auto result = runFirstInstall(ports);
    if (!result.installed) return {result.error, false, authorizationCancelled};
    return {QObject::tr("%1 is installed and ready to open.").arg(name), true};
}
#else
AppsInstallOutcome install(const QVariantMap &, QPromise<AppsInstallOutcome> &) {
    return {QObject::tr("Native installation is unavailable on this platform.")};
}
#endif
}

AppInstallController::AppInstallController(QObject *parent) : AppInstallController(install, parent) {}
AppInstallController::AppInstallController(Task task, QObject *parent) : QObject(parent), task_(std::move(task)) {
    pool_.setMaxThreadCount(1);
}
AppInstallController::~AppInstallController() { if (watcher_ && cancelAllowed_) watcher_->cancel(); }
bool AppInstallController::execute(const AppsInstallCommand &command) {
    if (command.kind == AppsInstallCommand::Kind::cancel) {
        if (!watcher_ || !busy_ || !cancelAllowed_) return false;
        watcher_->cancel();
        return true;
    }
    if (busy_ || !task_) return false;
    const auto release = command.release;
    busy_ = true;
    cancelAllowed_ = true;
    auto *watcher = new QFutureWatcher<AppsInstallOutcome>(this);
    watcher_ = watcher;
    const auto progress = [this, watcher] {
        const auto value = watcher->progressValue();
        const auto text = watcher->progressText();
        const auto stage = value >= 101 ? Stage::installing : value >= 100 ? Stage::verifying : Stage::downloading;
        if (stage != Stage::downloading) cancelAllowed_ = false;
        const auto percent = stage == Stage::downloading ? value : -1;
        if (!text.isEmpty()) {
            emit stageChanged(stage, percent, text);
            emit activityChanged(percent >= 0 ? tr("%1 %2%").arg(text).arg(percent) : text, true);
        }
    };
    connect(watcher, &QFutureWatcher<AppsInstallOutcome>::progressTextChanged, this, [progress](const QString &) { progress(); });
    connect(watcher, &QFutureWatcher<AppsInstallOutcome>::progressValueChanged, this, [progress](int) { progress(); });
    connect(watcher, &QFutureWatcher<AppsInstallOutcome>::finished, this, [this, watcher] {
        busy_ = false;
        cancelAllowed_ = false;
        watcher_ = nullptr;
        const auto result = watcher->isCanceled() ? AppsInstallOutcome{tr("Installation was cancelled."), false, true} : watcher->result();
        const bool cancelled = watcher->isCanceled() || result.cancelled;
        emit activityChanged(result.message, false);
        emit completed(result.message, result.installed, cancelled);
        emit operationFinished();
        watcher->deleteLater();
    });
    emit stageChanged(Stage::downloading, 0, tr("Preparing installer…"));
    emit activityChanged(tr("Preparing installer…"), true);
    watcher->setFuture(QtConcurrent::run(&pool_, [release, task = task_](QPromise<AppsInstallOutcome> &promise) {
        try { promise.addResult(task(release, promise)); }
        catch (const std::exception &) { promise.addResult({QObject::tr("The installation task failed unexpectedly.")}); }
    }));
    return true;
}
