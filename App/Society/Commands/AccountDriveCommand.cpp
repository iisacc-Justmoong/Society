#include "AccountDriveCommand.h"
#include <iiSocietyContainer>
#include <iiSocietyHelper/AccountSession.h>
#include <iiSocietyHelper/GroupSessionStore.h>
#include <iiAccountManager/SessionStore.h>
#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QJsonDocument>
#include <QTimer>

bool societySavedAccountContainerMatches(const QByteArray &snapshot, const QString &path,
                                         const QString &identifier, const QString &host) {
    if (path.isEmpty() || identifier.isEmpty() || host.isEmpty()) return false;
    const auto account = QJsonDocument::fromJson(snapshot).object().value("snapshot").toObject().value("account").toObject();
    const auto drive = account.value("societyContainerDrive").toObject();
    return drive.value("imagePath").toString() == path && drive.value("containerId").toString() == identifier
        && drive.value("hostDeviceId").toString() == host;
}

QJsonObject societyReplaceAccountContainer(const QString &path, int timeoutMs) {
    const auto reject = [](const QString &message, bool uncertain = false) {
        return QJsonObject{{"accepted", false}, {"error", message}, {"uncertain", uncertain}};
    };
    const auto selected = iiSocietyContainer::SharedStorage::open({}, nullptr, true);
#ifdef Q_OS_WIN
    constexpr auto pathCase = Qt::CaseInsensitive;
#else
    constexpr auto pathCase = Qt::CaseSensitive;
#endif
    if (!selected || !selected->drive().isReady() || !QDir::isAbsolutePath(path)
        || QDir::cleanPath(path).compare(selected->drive().rootPath(), pathCase) != 0)
        return reject(QStringLiteral("The requested folder is not the selected, ready Society container."));
    const auto root = selected->drive().rootPath(), identifier = selected->drive().identifier();
    if (identifier.isEmpty()) return reject(QStringLiteral("The selected container has no valid identity."));

    auto *store = GroupSessionStore::create();
    AccountSession account(QUrl(qEnvironmentVariable("SOCIETY_ACCOUNT_URL", "https://iisacc.com")), store, nullptr);
    store->setParent(&account);
    auto *manager = account.manager();
    QEventLoop loop;
    enum class Stage { Restoring, Reading, Replacing, Persisting, Finished };
    Stage stage = Stage::Restoring;
    QJsonObject result = reject(QStringLiteral("The account service did not respond."));
    const auto finish = [&](QJsonObject value) { result = std::move(value); stage = Stage::Finished; loop.quit(); };
    const auto confirmSaved = [&](bool changed) {
        stage = Stage::Persisting;
        // SessionStore serializes this read behind AccountManager's earlier
        // write. Returning at the HTTP acknowledgement would destroy the
        // store while that write is still queued and strand other processes
        // on the old account binding.
        store->read(manager->sessionStorageKey(), [&, changed](iisacc::accounts::SessionStore::Result saved) {
            if (stage != Stage::Persisting) return;
            if (saved.error == iisacc::accounts::SessionStore::Error::None
                && societySavedAccountContainerMatches(saved.data, root, identifier, manager->deviceInfo().value("id").toString()))
                finish({{"accepted", true}, {"changed", changed}, {"container", root}});
            else finish(reject(QStringLiteral("The account was updated but its local saved session could not be verified."), true));
        });
    };
    QObject::connect(manager, &iisacc::accounts::AccountManager::containerDriveSynchronized, &loop, [&] {
        if (stage != Stage::Reading) return;
        const auto current = manager->account()->societyContainerDrive();
        if (current.isEmpty() || current.value("hostDeviceId") != manager->deviceInfo().value("id")) {
            finish(reject(QStringLiteral("The account drive is not registered to this host."))); return;
        }
        if (current.value("containerId").toString() == identifier && current.value("imagePath").toString() == root) {
            confirmSaved(false); return;
        }
        const auto stillSelected = iiSocietyContainer::SharedStorage::open({}, nullptr, true);
        if (!stillSelected || !stillSelected->drive().isReady() || stillSelected->drive().identifier() != identifier
            || stillSelected->drive().rootPath().compare(root, pathCase) != 0) {
            finish(reject(QStringLiteral("The selected container changed before the account update."))); return;
        }
        if (!manager->replaceContainerDrive(root, identifier)) {
            finish(reject(QStringLiteral("The account drive replacement could not start."))); return;
        }
        stage = Stage::Replacing;
    });
    QObject::connect(manager, &iisacc::accounts::AccountManager::containerDriveUpdateFinished, &loop,
        [&](bool success, const QString &message) {
            if (stage != Stage::Replacing) return;
            const auto current = manager->account()->societyContainerDrive();
            if (success && current.value("containerId").toString() == identifier
                && current.value("imagePath").toString() == root
                && current.value("hostDeviceId") == manager->deviceInfo().value("id"))
                confirmSaved(true);
            else finish(reject(message.isEmpty() ? QStringLiteral("The account drive replacement was not verified.") : message, true));
        });
    QTimer retry, deadline;
    retry.setInterval(250); deadline.setSingleShot(true);
    QObject::connect(&retry, &QTimer::timeout, &loop, [&] {
        if (stage == Stage::Restoring && account.signedIn() && !account.busy() && manager->refreshContainerDrive())
            stage = Stage::Reading;
    });
    QObject::connect(&deadline, &QTimer::timeout, &loop, [&] {
        finish(reject(QStringLiteral("The account service did not respond; inspect the registration before retrying."),
                      stage == Stage::Replacing || stage == Stage::Persisting));
    });
    retry.start(); deadline.start(qMax(1, timeoutMs));
    loop.exec();
    return result;
}
