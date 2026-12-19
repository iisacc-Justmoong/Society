#include "AccountDriveRegistration.h"
#include <iiAccountManager>
#include <iiSocietyContainer>
#include <utility>

QString accountHostRegistrationPath(const QString &hosted, const QString &selected, const QString &remembered) {
    const auto &current = selected.isEmpty() ? remembered : selected;
    return !hosted.isEmpty() && hosted == current ? hosted : QString{};
}

AccountDriveRegistration::AccountDriveRegistration(iisacc::accounts::AccountManager *manager,
                                                   SelectedContainer selected, QObject *parent)
    : QObject(parent), manager_(manager), selected_(std::move(selected)) {
    // A cached empty account alone is not proof that no host is registered.
    // Only the SDK's successful authenticated read is allowed to trigger the
    // first claim; failed reads, local changes and pairing events do not.
    connect(manager_, &iisacc::accounts::AccountManager::containerDriveSynchronized, this, [this] {
        if (pending_ || !manager_->isAuthenticated() || !manager_->account()->societyContainerDrive().isEmpty()
            || manager_->deviceInfo().value("type").toString() != QLatin1String("pc") || !selected_) return;
        const auto path = selected_();
        // An empty SDK path means “open the system default”, not “no path”.
        // Never grant that ambient access when this owner has no selection.
        if (path.isEmpty()) return;
        const auto storage = iiSocietyContainer::SharedStorage::open(path, nullptr, true);
        if (!storage || !storage->drive().isReady()
            || storage->drive().rootPath() != path || storage->drive().identifier().isEmpty()) return;
        pending_ = manager_->setContainerDrive(path, storage->drive().identifier());
    });
    connect(manager_, &iisacc::accounts::AccountManager::containerDriveUpdateFinished, this,
            [this](bool, const QString &) { pending_ = false; });
    // Complete account requests supersede an in-flight location write without
    // necessarily emitting its completion signal. An authentication change
    // also invalidates it. Release only this local gate: a new write still
    // requires a later, successful empty-location read and revision check.
    connect(manager_, &iisacc::accounts::AccountManager::loadingChanged, this, [this] {
        if (manager_->isLoading()) pending_ = false;
    });
    connect(manager_, &iisacc::accounts::AccountManager::authenticatedChanged, this,
            [this] { pending_ = false; });
    // A complete request can fail validation before it enters Loading after
    // already superseding the write, so that failure must release the gate too.
    connect(manager_, &iisacc::accounts::AccountManager::failed, this,
            [this](iisacc::accounts::AccountManager::Error, const QString &) { pending_ = false; });
}
