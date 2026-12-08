#include "SocietyUpdateController.h"
#include <QCoreApplication>
#include <utility>

using iisacc::updates::native::UpdateManager;

namespace {
// A macOS application's executable lives at App.app/Contents/MacOS/name.
// Reject other layouts rather than snapshotting a directory chosen by guess.
std::filesystem::path runningApplication() {
#ifdef Q_OS_MACOS
    const std::filesystem::path executable(QCoreApplication::applicationFilePath().toStdString());
    const auto macos = executable.parent_path();
    const auto contents = macos.parent_path();
    const auto bundle = contents.parent_path();
    if (executable.is_absolute() && macos.filename() == "MacOS" && contents.filename() == "Contents" &&
        bundle.extension() == ".app") return bundle;
#endif
    return {};
}
}

SocietyUpdateController::SocietyUpdateController(ii::runtime::EventLoop &loop,
        iisacc::updates::native::UpdateFeed &feed,
        iisacc::updates::native::InstallationCoordinator *coordinator,
        const QString &currentVersion, QObject *parent, std::filesystem::path installedApplication)
    : QObject(parent), feed_(feed),
      installedApplication_(installedApplication.empty() ? runningApplication() : std::move(installedApplication)),
      manager_(loop, "society", currentVersion.toStdString()),
      statusText_(tr("Check for the latest Society release.")) {
    manager_.setUpdateFeed(&feed_);
    // This coordinator accepts installer packages only. It cannot be used for
    // a reconstructed application tree, even when a caller supplies one.
    (void)coordinator;
    manager_.stateChanged = [this] {
        using State = UpdateManager::State;
        const auto state = manager_.state();
        busy_ = state == State::Checking || state == State::Authorizing || state == State::PreparingPatch ||
            state == State::Downloading || state == State::ApplyingPatch || state == State::Verifying ||
            state == State::LaunchingInstaller || state == State::SchedulingInstaller;
        // Present each long-running phase immediately, including phases before the first byte arrives.
        switch (state) {
        case State::Authorizing: statusText_ = tr("Preparing update download…"); break;
        case State::PreparingPatch: statusText_ = tr("Checking the existing application…"); break;
        case State::Downloading: statusText_ = tr("Downloading update…"); break;
        case State::ApplyingPatch: statusText_ = tr("Reconstructing update…"); break;
        case State::Verifying: statusText_ = tr("Verifying update…"); break;
        case State::LaunchingInstaller: statusText_ = tr("Launching installer…"); break;
        case State::SchedulingInstaller: statusText_ = tr("Scheduling installation…"); break;
        default: break;
        }
        emit changed();
    };
    manager_.checkStarted = [this] {
        checking_ = true; available_ = false; latestVersion_.clear(); preparedPath_.clear();
        statusText_ = tr("Checking for updates…"); emit changed();
    };
    manager_.updateAvailable = [this](std::string version, std::string) {
        checking_ = false; available_ = true; latestVersion_ = QString::fromStdString(version);
        statusText_ = tr("Society %1 is available.").arg(latestVersion_);
        emit changed();
    };
    manager_.upToDate = [this](std::string) {
        checking_ = false; available_ = false;
        statusText_ = tr("Society is up to date."); emit changed();
    };
    manager_.checkFailed = [this](UpdateManager::Error, std::string detail) {
        checking_ = false; available_ = false;
        if (detail == "society-sign-in-required") statusText_ = tr("Sign in to Society to check for updates.");
        else if (detail == "No update is published") statusText_ = tr("No Society update is currently published.");
        else statusText_ = tr("Unable to check for updates. Check your sign-in and connection, then try again.");
        emit changed();
    };
    manager_.updateFailed = [this](UpdateManager::UpdateError error, std::string) {
        checking_ = false;
        available_ = manager_.state() == UpdateManager::State::UpdateAvailable;
        statusText_ = error == UpdateManager::UpdateError::Cancelled
            ? tr("Update download cancelled.") : tr("Unable to prepare the update. Try again.");
        emit changed();
    };
    manager_.downloadProgress = [this](std::int64_t received, std::int64_t total) {
        statusText_ = total > 0 ? tr("Downloading update… %1 of %2 bytes").arg(received).arg(total)
                                : tr("Downloading update…");
        emit changed();
    };
    manager_.installationScheduled = [this](std::string) {
        checking_ = false; available_ = false;
        statusText_ = tr("The update was scheduled; installation has not completed yet."); emit changed();
    };
}

SocietyUpdateController::~SocietyUpdateController() {
    manager_.stateChanged = {}; manager_.updateFailed = {};
    feed_.cancel();
    (void)manager_.cancelUpdate();
}

bool SocietyUpdateController::execute(Command command) {
    switch (command) {
    case Command::Check:
        return manager_.checkForUpdates();
    case Command::Prepare:
        if (!canPrepare()) return false;
        return manager_.prepareApplicationDelta(installedApplication_, [this](const iisacc::updates::native::PreparedApplication &application) {
            checking_ = false; available_ = false;
            preparedPath_ = QString::fromStdString(application.stagedPath.string());
            statusText_ = tr("Incremental update prepared at %1. Automatic installation is not yet available.").arg(preparedPath_);
            emit changed();
        });
    case Command::Install:
        return false;
    case Command::Cancel:
        return manager_.cancelUpdate();
    }
    return false;
}
