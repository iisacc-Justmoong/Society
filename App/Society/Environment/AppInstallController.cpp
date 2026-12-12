#include "AppInstallController.h"
#include "InstallArtifact.h"
#include "InstallTransfer.h"
#include "Shared/InstalledProductName.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QJsonDocument>
#include <QJsonObject>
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
#include "ManagedAppImage.h"
#include "Society/Updates/ManagedApplicationWorker.h"
#include "Society/Updates/ProductUpdateTargets.h"
#include "Society/Updates/UserReleaseSource.h"
#include <iiNetwork/Http.h>
#include <iiSDKCore/Runtime/EventLoop.h>
#include <iiUpdateManager/MacBundleTrust.h>
#include <filesystem>
#endif

namespace {
#if defined(SOCIETY_NATIVE_INSTALLER_AVAILABLE)
// Check both standard locations before a first install. An existing or partial
// app is never overwritten or treated as an update by this path.
bool targetPresent(const QString &name) {
    for (const auto &base : {QStringLiteral("/Applications"), QDir::homePath() + QStringLiteral("/Applications"),
                             QDir::homePath() + QStringLiteral("/Applications/iisacc")}) {
        for (const auto &bundle : society::products::bundleNames(name.toStdString())) {
            const QFileInfo candidate(base + QLatin1Char('/') + QString::fromStdString(bundle));
            if (candidate.exists() || candidate.isSymLink()) return true;
        }
    }
    return false;
}

// The catalogue supplies immutable image metadata from Society's signed
// resources. Network bytes stay in a private cache and are independently
// checked before the SDK reconstructs the application in private staging.
AppsInstallOutcome install(const QVariantMap &release, QPromise<AppsInstallOutcome> &promise,
                           AppsInstallControl &control) {
    using namespace iisacc::updates::native;
    const auto name = release.value("name").toString();
    const auto id = release.value("id").toString();
    auto version = release.value("version").toString();
    auto team = release.value("developerTeam").toString();
    const auto url = release.value("url").toUrl();
    auto expectedSize = release.value("sizeBytes").toLongLong();
    auto expectedHash = release.value("sha256").toByteArray();
    auto minimum = QVersionNumber::fromString(release.value("minimumSystemVersion").toString());
    const auto current = QVersionNumber::fromString(QSysInfo::productVersion());
    const auto bundleId = registeredProductBundleId(id.toStdString());
    QFile configuration(QStringLiteral(":/iisacc/distribution/macos-arm64.json"));
    const auto trustedTeam = configuration.open(QIODevice::ReadOnly)
        ? QJsonDocument::fromJson(configuration.readAll()).object().value("developerTeam").toString() : QString{};
    const auto cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (cache.isEmpty() || !QDir().mkpath(cache)) return {QObject::tr("The application download cache is unavailable.")};
    QTemporaryDir download(cache + QStringLiteral("/society-app-download-XXXXXX"));
    if (!download.isValid() || !QFile::setPermissions(download.path(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner))
        return {QObject::tr("A private application download directory could not be created.")};
    std::optional<UserRelease> userRelease;
    const auto userSource = release.value("userSourceDirectory").toString();
    if (id == QLatin1String("dreamscapes")) {
        // Dreamscapes never silently falls back to the operator's download
        // host. The user-selected folder is authenticated independently.
        userRelease = readUserRelease(userSource, download.path(), trustedTeam,
            [](const auto &path, auto bundle, auto targetVersion, auto developerTeam) {
                return verify_mac_bundle_trust(path, {std::string(bundle), std::string(targetVersion),
                                                     std::string(developerTeam)}) == MacBundleTrustResult::Verified;
            });
        if (!userRelease) return {QObject::tr("The selected Dreamscapes release could not be verified.")};
        version = userRelease->version;
        team = trustedTeam;
        expectedSize = static_cast<qint64>(userRelease->image.identity.size);
        expectedHash = QByteArray::fromStdString(userRelease->image.identity.sha256);
        minimum = QVersionNumber::fromString(userRelease->minimumSystemVersion);
    }
    const QRegularExpression namePattern(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9 ._-]{0,127}$"));
    const QRegularExpression versionPattern(QStringLiteral("^(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)$"));
    const QRegularExpression hashPattern(QStringLiteral("^[a-f0-9]{64}$"));
    const QRegularExpression teamPattern(QStringLiteral("^[A-Z0-9]{10}$"));
    const QRegularExpression pathPattern(QStringLiteral("^/archive/%1/macos-arm64/%2/[A-Za-z0-9][A-Za-z0-9._-]*\\.iiapp$")
        .arg(QRegularExpression::escape(id), QRegularExpression::escape(version)));
    if (bundleId.empty() || !namePattern.match(name).hasMatch() || !versionPattern.match(version).hasMatch() ||
        !teamPattern.match(team).hasMatch() || team != trustedTeam ||
        !hashPattern.match(QString::fromLatin1(expectedHash)).hasMatch() ||
        (!userRelease && (release.value("format").toString() != QStringLiteral("iiapp1") || !url.isValid() ||
        url.scheme() != QLatin1String("https") || url.host() != QLatin1String("downloads.iisacc.com") ||
        url.port() != -1 || !url.userInfo().isEmpty() || url.hasQuery() || url.hasFragment() ||
        !pathPattern.match(url.path(QUrl::FullyEncoded)).hasMatch())) || expectedSize <= 0 ||
        expectedSize > 1024ll * 1024 * 1024 || minimum.isNull() || current.isNull())
        return {QObject::tr("The application release information is invalid.")};
    if (QVersionNumber::compare(current, minimum) < 0)
        return {QObject::tr("This app requires macOS %1 or later.").arg(minimum.toString())};
    if (targetPresent(name)) return {QObject::tr("The app is already present. Refresh the catalogue before continuing.")};

    const auto image = download.filePath(QStringLiteral("application.iiapp"));
    promise.setProgressRange(0, 101);
    promise.setProgressValueAndText(0, userRelease ? QObject::tr("Copying %1 from your release folder…").arg(name)
                                                  : QObject::tr("Downloading %1…").arg(name));
    if (userRelease) {
        const bool copied = copyUserReleaseArtifact(userSource, userRelease->image, image,
                                                     [&] { return !promise.isCanceled(); });
        if (promise.isCanceled()) return {QObject::tr("Installation was cancelled."), false, true};
        if (!copied) return {QObject::tr("The selected application image did not match its signed release.")};
    } else {
    QSaveFile file(image); file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly) || !file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner))
        return {QObject::tr("The application image could not be created.")};
    ii::runtime::EventLoop loop;
    ii::network::Http client(loop);
    InstallerTransferRequest transfer;
    transfer.url = url.toString(QUrl::FullyEncoded).toStdString();
    transfer.expectedBytes = static_cast<std::uint64_t>(expectedSize);
    transfer.cancelled = [&] { return promise.isCanceled(); };
    transfer.consume = [&](std::string_view bytes) {
        const auto size = static_cast<qint64>(bytes.size());
        return file.write(bytes.data(), size) == size;
    };
    transfer.progress = [&](std::uint64_t received, std::uint64_t total) {
        promise.setProgressValueAndText(int(received * 99 / total), QObject::tr("Downloading %1…").arg(name));
    };
    const auto result = runInstallerTransfer(loop, client, transfer);
    if (result.error == InstallerTransferError::cancelled || promise.isCanceled())
        return {QObject::tr("Installation was cancelled."), false, true};
    if (result.error != InstallerTransferError::none || !file.commit())
        return {QObject::tr("The application download failed or was incomplete.")};
    }
    promise.setProgressValueAndText(100, QObject::tr("Verifying %1…").arg(name));
    QFile stored(image);
    if (!stored.open(QIODevice::ReadOnly) || !verifyInstallArtifact(stored, expectedSize, expectedHash))
        return {QObject::tr("The application image did not match its release checksum.")};
    stored.close();
    if (promise.isCanceled()) return {QObject::tr("Installation was cancelled."), false, true};
    if (targetPresent(name)) return {QObject::tr("The app appeared during download. Refresh before continuing.")};

    // A private parent makes the cooperative launch gate effective. Never
    // alter the permissions of an existing user directory to make it fit.
    const auto applications = QDir::home().filePath(QStringLiteral("Applications"));
    if (!ensureManagedApplicationDirectory(std::filesystem::path(applications.toUtf8().constData())))
        return {QObject::tr("Your Applications folder cannot safely contain managed apps.")};
    const auto apps = QDir(applications).filePath(QStringLiteral("iisacc"));
    QTemporaryDir staging(apps + QStringLiteral("/.society-app-stage-XXXXXX"));
    if (!staging.isValid() || !QFile::setPermissions(staging.path(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner))
        return {QObject::tr("A private application staging directory could not be created.")};
    const auto toPath = [](const QString &path) { return std::filesystem::path(path.toUtf8().constData()); };
    const ManagedAppImageRequest request{toPath(image), {static_cast<std::uint64_t>(expectedSize), expectedHash.toStdString()},
        toPath(staging.filePath(QStringLiteral("prepared.app"))),
        toPath(QDir(apps).filePath(QString::fromStdString(society::products::installedName(name.toStdString())) + QStringLiteral(".app")))};
    const MacBundleTrust trust{bundleId, version.toStdString(), team.toStdString()};
    bool targetAppeared = false;
    const auto applied = installManagedAppImage(request,
        [&](const auto &path) { return verify_mac_bundle_trust(path, trust) == MacBundleTrustResult::Verified &&
                                       managedApplicationSupportsGate(path); },
        [&] {
            if (targetPresent(name)) { targetAppeared = true; return false; }
            auto expected = AppsInstallControl::State::cancellable;
            if (!control.state.compare_exchange_strong(expected, AppsInstallControl::State::publishing)) return false;
            promise.setProgressValueAndText(101, QObject::tr("Installing %1…").arg(name));
            return true;
        });
    if (applied == ManagedAppImageResult::cancelled && targetAppeared)
        return {QObject::tr("The app appeared during installation. Refresh before continuing.")};
    if (applied == ManagedAppImageResult::cancelled) return {QObject::tr("Installation was cancelled."), false, true};
    if (applied == ManagedAppImageResult::recoveryRequired) {
        staging.setAutoRemove(false);
        return {QObject::tr("Installation requires recovery. The staged files were preserved.")};
    }
    if (applied == ManagedAppImageResult::targetExists)
        return {QObject::tr("The app is already present. Refresh the catalogue before continuing.")};
    if (applied != ManagedAppImageResult::installed)
        return {QObject::tr("The application could not be verified or installed.")};
    return {QObject::tr("%1 is installed and ready to open.").arg(name), true};
}
#else
AppsInstallOutcome install(const QVariantMap &, QPromise<AppsInstallOutcome> &, AppsInstallControl &) {
    return {QObject::tr("Native installation is unavailable on this platform.")};
}
#endif
}

AppInstallController::AppInstallController(QObject *parent) : AppInstallController(install, parent) {}
AppInstallController::AppInstallController(Task task, QObject *parent) : QObject(parent), task_(std::move(task)) {
    pool_.setMaxThreadCount(1);
}
AppInstallController::~AppInstallController() {
    if (!watcher_ || !control_) return;
    auto expected = AppsInstallControl::State::cancellable;
    if (control_->state.compare_exchange_strong(expected, AppsInstallControl::State::cancelled)) watcher_->cancel();
}
bool AppInstallController::execute(const AppsInstallCommand &command) {
    if (command.kind == AppsInstallCommand::Kind::cancel) {
        if (!watcher_ || !busy_ || !cancelAllowed_ || !control_) return false;
        auto expected = AppsInstallControl::State::cancellable;
        if (!control_->state.compare_exchange_strong(expected, AppsInstallControl::State::cancelled)) return false;
        watcher_->cancel();
        return true;
    }
    if (busy_ || !task_) return false;
    const auto release = command.release;
    busy_ = true;
    cancelAllowed_ = true;
    control_ = std::make_shared<AppsInstallControl>();
    const auto control = control_;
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
        control_.reset();
        const auto result = watcher->isCanceled() ? AppsInstallOutcome{tr("Installation was cancelled."), false, true} : watcher->result();
        const bool cancelled = watcher->isCanceled() || result.cancelled;
        emit activityChanged(result.message, false);
        emit completed(result.message, result.installed, cancelled);
        emit operationFinished();
        watcher->deleteLater();
    });
    emit stageChanged(Stage::downloading, 0, tr("Preparing app…"));
    emit activityChanged(tr("Preparing app…"), true);
    watcher->setFuture(QtConcurrent::run(&pool_, [release, task = task_, control](QPromise<AppsInstallOutcome> &promise) {
        try { promise.addResult(task(release, promise, *control)); }
        catch (const std::exception &) { promise.addResult({QObject::tr("The installation task failed unexpectedly.")}); }
    }));
    return true;
}
