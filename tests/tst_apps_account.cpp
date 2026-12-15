#include "Society/Native/AppsAccountAdapter.h"
#include "Society/Account/AccountController.h"
#include "Society/State/GroupSessionStore.h"
#include "AccountServer.h"
#include "MemorySessionStore.h"
#include <ApplicationStorage.h>
#include <iiAccountManager/CoreCooldown.h>
#include <iiSocietyContainer>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>

using namespace iisacc::accounts::presentation;

namespace {
QJsonObject brokerRequest(const QString &path, const QJsonObject &input) {
    QLocalSocket socket;
    socket.connectToServer(path);
    if (!socket.waitForConnected(2000)) return {};
    const auto body = QJsonDocument(input).toJson(QJsonDocument::Compact);
    const auto size = quint32(body.size());
    QByteArray frame;
    frame.append(char(size >> 24)); frame.append(char(size >> 16)); frame.append(char(size >> 8)); frame.append(char(size));
    socket.write(frame + body);
    QByteArray bytes;
    QElapsedTimer elapsed; elapsed.start();
    quint32 length = 0;
    while (elapsed.elapsed() < 5000) {
        QCoreApplication::processEvents();
        bytes += socket.readAll();
        if (bytes.size() >= 4) {
            const auto *data = reinterpret_cast<const unsigned char *>(bytes.constData());
            length = (quint32(data[0]) << 24) | (quint32(data[1]) << 16) | (quint32(data[2]) << 8) | data[3];
            if (bytes.size() >= int(length + 4)) break;
        }
        QTest::qWait(5);
    }
    return length && bytes.size() >= int(length + 4) ? QJsonDocument::fromJson(bytes.mid(4, length)).object() : QJsonObject{};
}
}

class AppsAccountTests final : public QObject {
    Q_OBJECT
private slots:
    void licenseRefreshWaitsForLoginAndHandlesLateObservation_data() {
        QTest::addColumn<bool>("observeBeforeLogin");
        QTest::newRow("before-login") << true;
        QTest::newRow("after-login") << false;
    }
    // A login publishes authentication and session changes together. The
    // native observer must survive both and support an already restored session.
    void licenseRefreshWaitsForLoginAndHandlesLateObservation() {
        QFETCH(bool, observeBeforeLogin);
        AccountServer server;
        QVERIFY(server.server.listen(QHostAddress::LocalHost));
        MemorySessionStore tokens;
        AccountController account(server.url());
        auto *licenses = account.manager()->licenseManager();
        licenses->setTrustedKeys({{"fixture-owned-license", QByteArray::fromStdString(license_fixture::public_key())}});
        QVERIFY(licenses->setTokenStore(&tokens));
        if (observeBeforeLogin) QVERIFY(observeAppsAccountLicenses(account.manager(), &account));
        QVERIFY(account.login("builder@example.com", "FixtureOnly1!"));
        QTRY_VERIFY_WITH_TIMEOUT(account.signedIn(), 10000);
        if (!observeBeforeLogin) QVERIFY(observeAppsAccountLicenses(account.manager(), &account));
        QTRY_COMPARE_WITH_TIMEOUT(server.licenseRequests, 1, 4000);
        QTRY_COMPARE_WITH_TIMEOUT(licenses->code(), QStringLiteral("verified"), 4000);
        auto device = account.manager()->deviceInfo();
        device.insert("name", QStringLiteral("Account fixture device"));
        QVERIFY(account.manager()->setDeviceInfo(device));
        QTRY_COMPARE_WITH_TIMEOUT(licenses->code(), QStringLiteral("local_token"), 4000);
        QCOMPARE(server.licenseRequests, 1);
    }

    void sdkCooldownUsesTheSelectedCoreAndCanCancel() {
        ii::runtime::EventLoop loop;
        auto schedule = coreCooldownScheduler(loop.sender());
        bool called = false;
        auto cancel = schedule(std::chrono::milliseconds(1), [&] { called = true; });
        QVERIFY(cancel.has_value());
        QTest::qWait(5);
        (void)loop.poll();
        QVERIFY(called);
        called = false;
        cancel = schedule(std::chrono::milliseconds(1), [&] { called = true; });
        QVERIFY(cancel.has_value());
        (*cancel)();
        QTest::qWait(5);
        (void)loop.poll();
        QVERIFY(!called);
    }

    void freshStorageIsCreatedAndExistingSelectionIsPreserved() {
        QTemporaryDir dir(QDir::cleanPath(QStringLiteral(SOCIETY_TEST_RESOURCES) + "/../../.apps-storage-XXXXXX"));
        QVERIFY(dir.isValid());
        const auto oldRoot = qgetenv("IISACC_SHARED_STORAGE_ROOT");
        const auto oldSettings = qgetenv("SOCIETY_STORAGE_SETTINGS_PATH");
        const auto oldContainer = qgetenv("SOCIETY_CONTAINER_PATH");
        const bool hadRoot = qEnvironmentVariableIsSet("IISACC_SHARED_STORAGE_ROOT");
        const bool hadSettings = qEnvironmentVariableIsSet("SOCIETY_STORAGE_SETTINGS_PATH");
        const bool hadContainer = qEnvironmentVariableIsSet("SOCIETY_CONTAINER_PATH");
        const auto restore = qScopeGuard([&] {
            if (hadRoot) qputenv("IISACC_SHARED_STORAGE_ROOT", oldRoot); else qunsetenv("IISACC_SHARED_STORAGE_ROOT");
            if (hadSettings) qputenv("SOCIETY_STORAGE_SETTINGS_PATH", oldSettings); else qunsetenv("SOCIETY_STORAGE_SETTINGS_PATH");
            if (hadContainer) qputenv("SOCIETY_CONTAINER_PATH", oldContainer); else qunsetenv("SOCIETY_CONTAINER_PATH");
        });
        qputenv("IISACC_SHARED_STORAGE_ROOT", dir.path().toUtf8());
        qputenv("SOCIETY_STORAGE_SETTINGS_PATH", (dir.path() + "/absent-settings.json").toUtf8());
        qunsetenv("SOCIETY_CONTAINER_PATH");
        QString error;
        const auto first = iiSocietyContainer::ApplicationStorage::openForApplication("com.iisacc.society", &error);
        QVERIFY2(first.has_value(), qPrintable(error));
        const auto root = first->drive().rootPath();
        QVERIFY(QFileInfo::exists(root));
        const auto reopened = iiSocietyContainer::ApplicationStorage::openForApplication("com.iisacc.society", &error);
        QVERIFY2(reopened.has_value(), qPrintable(error));
        QCOMPARE(reopened->drive().rootPath(), root);
        const auto observed = iiSocietyContainer::SharedStorage::open({}, &error, true);
        QVERIFY2(observed.has_value(), qPrintable(error));
        QCOMPARE(observed->drive().rootPath(), root);
        QFile broken(dir.path() + "/absent-settings.json");
        QVERIFY(broken.open(QIODevice::WriteOnly));
        QCOMPARE(broken.write("invalid selection"), qint64(17));
        broken.close();
        QVERIFY(!iiSocietyContainer::ApplicationStorage::openForApplication("com.iisacc.society", &error));
        QVERIFY(broken.open(QIODevice::ReadOnly));
        QCOMPARE(broken.readAll(), QByteArray("invalid selection"));
        QVERIFY(QFileInfo::exists(root));
    }

    void loginPersistsForTheBrokerAndLogoutRevokesIt() {
        AccountServer server;
        QVERIFY(server.server.listen(QHostAddress::LocalHost));
        QTemporaryDir dir(QDir::cleanPath(QStringLiteral(SOCIETY_TEST_RESOURCES) + "/../../.apps-account-XXXXXX"));
        QVERIFY(dir.isValid());
        QObject receiver;
        QThread thread;
        auto *worker = new QObject;
        worker->moveToThread(&thread);
        QObject::connect(&thread, &QThread::finished, worker, &QObject::deleteLater);
        thread.start();
        const auto stop = qScopeGuard([&] { thread.quit(); thread.wait(); });

        auto model = std::make_shared<AccountViewModel>();
        const std::weak_ptr<AccountViewModel> weak = model;
        AppsAccountAdapter *adapter = nullptr;
        AccountController *gui = nullptr;
        GroupSessionStore *saved = nullptr, *brokerStore = nullptr;
        MemorySessionStore *keys = nullptr, *tokens = nullptr;
        const auto stateDirectory = dir.filePath("state");
        const auto serviceUrl = server.url();
        QVERIFY(QMetaObject::invokeMethod(worker, [&] {
            keys = new MemorySessionStore(worker);
            tokens = new MemorySessionStore(worker);
            saved = new GroupSessionStore(stateDirectory, keys, nullptr, worker);
            gui = new AccountController(serviceUrl, saved, worker);
            adapter = new AppsAccountAdapter(gui->manager(), [weak, &receiver](AppsAccountAdapter::Snapshot snapshot) {
                QMetaObject::invokeMethod(&receiver, [weak, snapshot = std::move(snapshot)] {
                    if (auto live = weak.lock()) (void)live->update.send(snapshot);
                }, Qt::QueuedConnection);
            }, {}, worker);
        }, Qt::BlockingQueuedConnection));
        const auto dispatch = [&](AppsAccountCommand command) {
            bool accepted = false;
            const bool sent = QMetaObject::invokeMethod(worker, [&, command = std::move(command)] {
                accepted = adapter->execute(command);
            }, Qt::BlockingQueuedConnection);
            return sent && accepted;
        };
        model->setActions(appsAccountActions(dispatch));
        QVERIFY(dispatch({.kind = AppsAccountCommand::Kind::show}));
        QTRY_VERIFY_WITH_TIMEOUT(model->showLogin.get() && !model->restoring.get(), 10000);

        server.status = 401;
        model->loginEmail.set("builder@example.com");
        model->loginPassword.set("wrong-password");
        model->login();
        QTRY_VERIFY_WITH_TIMEOUT(!model->error.get().empty() && !model->loading.get(), 10000);
        QVERIFY(model->loginPassword.get().empty());
        QVERIFY(model->showLogin.get());

        server.status = 200;
        model->loginEmail.set("builder@example.com");
        model->loginPassword.set("FixtureOnly1!");
        model->login();
        QTRY_VERIFY_WITH_TIMEOUT(model->showAccount.get() && !model->loading.get(), 10000);
        bool hasSavedSession = false;
        QString sessionKey;
        QTRY_VERIFY_WITH_TIMEOUT(([&] {
            QMetaObject::invokeMethod(worker, [&] {
                sessionKey = gui->manager()->sessionStorageKey();
                hasSavedSession = !saved->recordRevision(sessionKey).isEmpty();
            }, Qt::BlockingQueuedConnection);
            return hasSavedSession;
        })(), 10000);
        QVERIFY(model->loginPassword.get().empty());
        const auto recordName = QString::fromLatin1(QCryptographicHash::hash(sessionKey.toUtf8(), QCryptographicHash::Sha256).toHex()) + ".state";
        QFile record(QDir(stateDirectory).filePath(recordName));
        QVERIFY(record.open(QIODevice::ReadOnly));
        const auto ciphertext = record.readAll();
        QVERIFY(ciphertext.startsWith("SGS1"));
        QVERIFY(!ciphertext.contains("FixtureOnly1!"));
        record.close();

        QString brokerPath, deviceId;
        bool listening = false;
        QVERIFY(QMetaObject::invokeMethod(worker, [&] {
            auto *daemon = new AccountController(serviceUrl, worker);
            daemon->setBrokerAccountFactory([&](QObject *parent) {
                brokerStore = new GroupSessionStore(stateDirectory, keys, nullptr, parent);
                auto *restored = new AccountController(serviceUrl, brokerStore, parent);
                brokerStore->setParent(restored);
                restored->manager()->licenseManager()->setTrustedKeys({{"fixture-owned-license", QByteArray::fromStdString(license_fixture::public_key())}});
                restored->manager()->licenseManager()->setTokenStore(tokens);
                return restored;
            });
            daemon->setBrokerAccountRevision([&](AccountController *restored) {
                return brokerStore && restored ? brokerStore->recordRevision(restored->manager()->sessionStorageKey()) : QByteArray{};
            });
            listening = daemon->startLocalLicenseBroker(dir.path(), false);
            brokerPath = daemon->localLicenseBrokerPath();
            deviceId = daemon->manager()->deviceInfo().value("id").toString();
        }, Qt::BlockingQueuedConnection));
        QVERIFY(listening);
        const QJsonObject request{{"operation", "local-license-v2"}, {"productId", "dreamscapes"},
            {"appId", "com.iisacc.dreamscapes"}, {"deviceId", deviceId},
            {"requestId", "fa37a985-5c4d-48e7-8343-82cc7254536f"}};
        QJsonObject grant;
        QTRY_VERIFY_WITH_TIMEOUT((grant = brokerRequest(brokerPath, request)).value("localToken").isString(), 10000);
        QVERIFY(!grant.value("localToken").toString().isEmpty());

        model->logout();
        QTRY_VERIFY_WITH_TIMEOUT(model->showLogin.get() && !model->loading.get(), 10000);
        const auto revoked = brokerRequest(brokerPath, request);
        QVERIFY(revoked.value("localToken").toString().isEmpty());
        QCOMPARE(revoked.value("code").toString(), QStringLiteral("society_account_required"));
        QVERIFY(!revoked.value("allowed").toBool());
        model->setActions({});
    }
};

QTEST_GUILESS_MAIN(AppsAccountTests)
#include "tst_apps_account.moc"
