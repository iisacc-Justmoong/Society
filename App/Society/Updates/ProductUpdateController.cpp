#include "ProductUpdateController.h"

#include <utility>

using Manager = iisacc::updates::native::UpdateManager;
using Phase = ProductUpdateSnapshot::Phase;

ProductUpdateController::ProductUpdateController(
        std::unique_ptr<iisacc::updates::native::UpdateFeed> feed, std::string product,
        std::string currentVersion, Publish publish, std::filesystem::path installedApplication, QObject *parent,
        bool productDirectory)
    : QObject(parent), feed_(std::move(feed)), manager_(loop_, product, currentVersion),
      installedApplication_(std::move(installedApplication)),
      publish_(std::move(publish)), productDirectory_(productDirectory) {
    snapshot_.product = std::move(product);
    snapshot_.currentVersion = std::move(currentVersion);
    manager_.setUpdateFeed(feed_.get());
    pump_.setInterval(20);
    connect(&pump_, &QTimer::timeout, this, [this] { (void)loop_.poll(); });
    manager_.stateChanged = [this] {
        const auto state = manager_.state();
        const bool busy = state == Manager::State::Checking || state == Manager::State::Authorizing ||
            state == Manager::State::Downloading || state == Manager::State::Verifying ||
            state == Manager::State::PreparingPatch || state == Manager::State::ApplyingPatch;
        if (busy && !pump_.isActive()) pump_.start();
        if (!busy) pump_.stop();
        if (state == Manager::State::Authorizing) send(Phase::downloading, "Preparing update…");
        if (state == Manager::State::Verifying) send(Phase::verifying, "Verifying update…");
    };
    manager_.checkStarted = [this] {
        snapshot_.latestVersion.clear(); snapshot_.application = {};
        send(Phase::checking, "Checking for updates…");
    };
    manager_.updateAvailable = [this](std::string version, std::string) {
        snapshot_.latestVersion = std::move(version);
        const bool retry = std::exchange(prepareAfterCheck_, false);
        send(Phase::available);
        if (retry && !execute(Command::prepare))
            send(Phase::failed, "The update could not be prepared.");
    };
    manager_.upToDate = [this](std::string version) {
        prepareAfterCheck_ = false;
        snapshot_.latestVersion = std::move(version);
        send(Phase::current);
    };
    manager_.checkFailed = [this](Manager::Error, std::string detail) {
        prepareAfterCheck_ = false;
        send(Phase::failed, detail == "society-sign-in-required"
            ? "Sign in to Society to check for updates."
            : "The update could not be checked. Check your account and connection.");
    };
    manager_.updateFailed = [this](Manager::UpdateError error, std::string) {
        send(error == Manager::UpdateError::Cancelled ? Phase::cancelled : Phase::failed,
             error == Manager::UpdateError::Cancelled ? "Update download cancelled."
                                                     : "The update could not be prepared.");
    };
    manager_.downloadProgress = [this](std::int64_t received, std::int64_t total) {
        const auto percent = total > 0 ? std::to_string(received * 100 / total) + "%" : std::string{};
        send(Phase::downloading, percent.empty() ? "Downloading update…" : "Downloading update… " + percent);
    };
}

ProductUpdateController::~ProductUpdateController() {
    manager_.stateChanged = {}; manager_.updateFailed = {};
    (void)manager_.cancelUpdate();
    if (feed_) feed_->cancel();
}

void ProductUpdateController::send(Phase phase, std::string message) {
    snapshot_.phase = phase;
    snapshot_.message = std::move(message);
    if (publish_) publish_(snapshot_);
}

bool ProductUpdateController::execute(Command command) {
    if (!feed_) return false;
    switch (command) {
    case Command::check:
        prepareAfterCheck_ = false;
        return manager_.checkForUpdates();
    case Command::prepare:
        if (manager_.state() == Manager::State::Failed || manager_.state() == Manager::State::Prepared) {
            prepareAfterCheck_ = true;
            const bool started = manager_.checkForUpdates();
            if (!started) prepareAfterCheck_ = false;
            return started;
        }
        {
        const auto completion = [this](const auto &application) {
            snapshot_.application = application;
            send(Phase::prepared, "The incremental application update is ready to apply.");
        };
        return productDirectory_ ? manager_.prepareProductDirectoryDelta(installedApplication_, completion)
                                 : manager_.prepareApplicationDelta(installedApplication_, completion);
        }
    case Command::checkAndPrepare:
        // A user action may arrive while the automatic account check is in
        // progress. Keep the intent, but never request a grant until that
        // check has confirmed the current release.
        if (manager_.state() == Manager::State::Checking) {
            prepareAfterCheck_ = true;
            return true;
        }
        if (manager_.state() == Manager::State::Idle || manager_.state() == Manager::State::Failed ||
            manager_.state() == Manager::State::Prepared) {
            prepareAfterCheck_ = true;
            const bool started = manager_.checkForUpdates();
            if (!started) prepareAfterCheck_ = false;
            return started;
        }
        return execute(Command::prepare);
    case Command::cancel:
        prepareAfterCheck_ = false;
        return manager_.cancelUpdate();
    }
    return false;
}
