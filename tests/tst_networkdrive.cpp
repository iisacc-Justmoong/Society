#include "MobileNetworkDevice.h"
#include "AuthenticatedNetworkFixture.h"
#include "FakeDiscoveryService.h"
#include "Daemon/AccountDriveRegistration.h"
#include "Daemon/AccountRecordWatcher.h"
#include "Society/Network/PairingCredentials.h"
#include "Society/Network/NetworkDriveController.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTcpServer>
#include <QTest>
#include <QMetaProperty>
#include <QElapsedTimer>
#include <QProcess>
#include <QProcessEnvironment>

using namespace iiWebServer;
class NetworkDriveTests : public QObject {
    Q_OBJECT
private slots:
    // A native daemon must wait for the authenticated account read before it
    // claims the first drive, and must never replace another device's host.
    void firstHostRegistrationFollowsVerifiedAccountRead() {
        QTemporaryDir first(SOCIETY_TEST_DIRECTORY "/first-host-XXXXXX.societycontainer");
        QTemporaryDir second(SOCIETY_TEST_DIRECTORY "/other-host-XXXXXX.societycontainer");
        QVERIFY(iiSocietyContainer::SocietyDrive::create(first.path()));
        QVERIFY(iiSocietyContainer::SocietyDrive::create(second.path()));
        AccountServer authority; QVERIFY(authority.server.listen(QHostAddress::LocalHost));
        MemorySessionStore firstStore, secondStore;
        AccountController owner(authority.url(), &firstStore, nullptr);
        auto ownerDevice = owner.manager()->deviceInfo(); ownerDevice["id"] = QString(64, 'a');
        QVERIFY(owner.manager()->setDeviceInfo(ownerDevice));
        AccountDriveRegistration registerOwner(owner.manager(), [&] { return first.path(); });
        QVERIFY(authority.profile.value("societyContainerDrive").isNull());
        QVERIFY(owner.login("builder@example.com", "FixtureOnly1!"));
        QTRY_COMPARE_WITH_TIMEOUT(authority.profile.value("societyContainerDrive").toObject().value("hostDeviceId").toString(), QString(64, 'a'), 10000);
        const auto registered = authority.profile.value("societyContainerDrive").toObject();
        QCOMPARE(registered.value("containerId").toString(), iiSocietyContainer::SocietyDrive::open(first.path())->identifier());
        QCOMPARE(registered.value("imagePath").toString(), first.path());

        AccountController other(authority.url(), &secondStore, nullptr);
        auto otherDevice = other.manager()->deviceInfo(); otherDevice["id"] = QString(64, 'b');
        QVERIFY(other.manager()->setDeviceInfo(otherDevice));
        AccountDriveRegistration registerOther(other.manager(), [&] { return second.path(); });
        QSignalSpy reads(other.manager(), &iisacc::accounts::AccountManager::containerDriveSynchronized);
        QVERIFY(other.login("builder@example.com", "FixtureOnly1!"));
        QTRY_VERIFY_WITH_TIMEOUT(!reads.isEmpty(), 10000);
        QCOMPARE(authority.profile.value("societyContainerDrive").toObject(), registered);
        int writes = 0;
        for (const auto &request : authority.requests) if (request.contains("containerDrive")) ++writes;
        QCOMPARE(writes, 1);
    }

    // Independent processes share encrypted state, not live AccountController
    // objects. Observe only the account record, including its revocation.
    void accountRecordChangesInvalidateTheNetworkSession() {
        QTemporaryDir root(SOCIETY_TEST_DIRECTORY "/account-watch-XXXXXX"); QVERIFY(root.isValid());
        const auto directory = root.filePath("state");
        MemorySessionStore keys;
        GroupSessionStore writer(directory, &keys, nullptr), reader(directory, &keys, nullptr);
        const QString key = QStringLiteral("account-fixture");
        AccountRecordWatcher watcher(directory, [&] { return reader.recordRevision(key); });
        QSignalSpy changes(&watcher, &AccountRecordWatcher::revisionChanged);
        const auto write = [&](const QString &record, const QByteArray &value) {
            bool done = false; iisacc::accounts::SessionStore::Error result = iisacc::accounts::SessionStore::Error::Unavailable;
            writer.write(record, value, [&](auto outcome) { result = outcome.error; done = true; });
            QTRY_VERIFY(done); QCOMPARE(result, iisacc::accounts::SessionStore::Error::None);
        };
        write(key, "first session"); QTRY_COMPARE(changes.size(), 1);
        write("pairing-fixture", "unrelated"); QTest::qWait(200); QCOMPARE(changes.size(), 1);
        write(key, "replacement session"); QTRY_COMPARE(changes.size(), 2);
        bool removed = false;
        writer.remove(key, [&](auto result) { removed = result.error == iisacc::accounts::SessionStore::Error::None; });
        QTRY_VERIFY(removed); QTRY_COMPARE(changes.size(), 3);
        QVERIFY(reader.recordRevision(key).isEmpty());
    }

    void accountSessionFollowsLoginAndLogoutFromSeparateStore() {
        QTemporaryDir root(SOCIETY_TEST_DIRECTORY "/account-handoff-XXXXXX"); QVERIFY(root.isValid());
        AccountServer authority; QVERIFY(authority.server.listen(QHostAddress::LocalHost));
        MemorySessionStore keys;
        GroupSessionStore windowStore(root.filePath("state"), &keys, nullptr);
        GroupSessionStore daemonStore(root.filePath("state"), &keys, nullptr);
        AccountController window(authority.url(), &windowStore, nullptr);
        auto device = window.manager()->deviceInfo(); device["id"] = QString(64, 'a');
        QVERIFY(window.manager()->setDeviceInfo(device));
        std::unique_ptr<AccountController> daemon;
        const auto recreate = [&] {
            daemon.reset();
            daemon = std::make_unique<AccountController>(authority.url(), &daemonStore, nullptr);
            QVERIFY(daemon->manager()->setDeviceInfo(device));
        };
        recreate();
        AccountRecordWatcher watcher(root.filePath("state"), [&] {
            return daemonStore.recordRevision(window.manager()->sessionStorageKey());
        });
        QObject scope;
        connect(&watcher, &AccountRecordWatcher::revisionChanged, &scope, [&] {
            QTimer::singleShot(0, &scope, recreate);
        });
        QVERIFY(window.login("builder@example.com", "FixtureOnly1!"));
        QTRY_VERIFY_WITH_TIMEOUT(daemon && daemon->signedIn(), 10000);
        QCOMPARE(daemon->manager()->sessionBinding(), window.manager()->sessionBinding());
        QVERIFY(window.logout());
        QTRY_VERIFY_WITH_TIMEOUT(daemon && !daemon->signedIn(), 10000);
    }

    // Pagination is pinned to the host's directory version and a substituted
    // container response must never be exposed to the file browser.
    void remoteContainerPagesStayBoundToTheirHost() {
        const auto container = QUuid::createUuid().toString(QUuid::WithoutBraces);
        RemoteContainerAccess *access = nullptr;
        QList<QJsonObject> envelopes; int sends = 0;
        RemoteContainerAccess router([&](const QString &peer, const QJsonObject &envelope) {
            if (peer != QLatin1String("host")) return QString{};
            envelopes.append(envelope); const auto request = envelope.value("message").toObject();
            const auto id = QString::number(++sends);
            QJsonObject response;
            if (sends == 1) response = {{"ok", true}, {"pending", true}};
            else {
                QJsonObject result{{"ok", true}, {"container", sends == 4 ? QUuid::createUuid().toString(QUuid::WithoutBraces) : container},
                    {"version", "directory-v1"}, {"nextCursor", sends == 2 ? "first" : ""},
                    {"entries", QJsonArray{QJsonObject{{"path", "models/first"}, {"name", "first"}, {"kind", "file"}, {"size", "1"}}}}};
                response = {{"ok", true}, {"result", result}};
            }
            QTimer::singleShot(0, this, [&, id, response] { access->receive(id, response, "local"); });
            return id;
        });
        access = &router;
        QSignalSpy replies(&router, &RemoteContainerAccess::completed);
        const auto first = router.request("host", {{"op", "list"}, {"path", "models"}}, "account-scope", container);
        QVERIFY(!first.isEmpty()); QTRY_COMPARE(replies.size(), 1);
        QVERIFY(replies.first()[1].toJsonObject().value("ok").toBool());
        QCOMPARE(envelopes.size(), 2); // A pending job keeps its original token.
        QCOMPARE(envelopes[0].value("token"), envelopes[1].value("token"));
        const auto next = router.request("host", {{"op", "list"}, {"path", "models"}, {"cursor", "first"}}, "account-scope", container);
        QVERIFY(!next.isEmpty()); QTRY_COMPARE(replies.size(), 2);
        QCOMPARE(envelopes.last().value("message").toObject().value("version").toString(), QString("directory-v1"));
        QVERIFY(replies.last()[1].toJsonObject().value("ok").toBool());
        const auto changed = router.request("host", {{"op", "list"}, {"path", "models"}}, "account-scope", container);
        QVERIFY(!changed.isEmpty()); QTRY_COMPARE(replies.size(), 3);
        QCOMPARE(replies.last()[1].toJsonObject().value("error").toString(), QString("host_container_changed"));
    }

    // Both controllers use the real desktop role. The selected client package
    // remains independent while authenticated TLS exposes the host's Files.
    void twoDesktopsAccessTheRegisteredHostsFiles() {
        const auto previous = qgetenv("SOCIETY_TEST_ACCOUNT_DISCOVERY");
        qputenv("SOCIETY_TEST_ACCOUNT_DISCOVERY", "1");
        const auto restore = qScopeGuard([&] { if (previous.isNull()) qunsetenv("SOCIETY_TEST_ACCOUNT_DISCOVERY"); else qputenv("SOCIETY_TEST_ACCOUNT_DISCOVERY", previous); });
        QTemporaryDir root(SOCIETY_TEST_DIRECTORY "/desktop-host-XXXXXX.societycontainer");
        QTemporaryDir local(SOCIETY_TEST_DIRECTORY "/desktop-client-XXXXXX.societycontainer");
        QVERIFY(iiSocietyContainer::SocietyDrive::create(root.path()));
        const auto ownDrive = iiSocietyContainer::SocietyDrive::create(local.path()); QVERIFY(ownDrive);
        QFile source(root.filePath("Files/from-host.txt")); QVERIFY(source.open(QIODevice::WriteOnly));
        QCOMPARE(source.write("private network bytes"), qint64(21)); source.close();
        const QByteArray modelBytes(700123, 'm');
        QFile model(root.filePath("Models/weights.bin")); QVERIFY(model.open(QIODevice::WriteOnly));
        QCOMPARE(model.write(modelBytes), qint64(modelBytes.size())); model.close();
        QFile preserved(local.filePath("Files/local.txt")); QVERIFY(preserved.open(QIODevice::WriteOnly));
        QCOMPARE(preserved.write("local data"), qint64(10)); preserved.close();
        const QByteArray outgoingBytes(700123, 'u');
        QFile outgoing(local.filePath("Files/to-host.bin")); QVERIFY(outgoing.open(QIODevice::WriteOnly));
        QCOMPARE(outgoing.write(outgoingBytes), qint64(outgoingBytes.size())); outgoing.close();
        QFile collision(root.filePath("Files/already-there.txt")); QVERIFY(collision.open(QIODevice::WriteOnly));
        QCOMPARE(collision.write("host original"), qint64(13)); collision.close();
        QFile competing(local.filePath("Files/already-there.txt")); QVERIFY(competing.open(QIODevice::WriteOnly));
        QCOMPARE(competing.write("client original"), qint64(15)); competing.close();
        AuthenticatedNetworkFixture identity; QVERIFY(identity.start(root.path(), true));
        identity.hostAccount->setAutomaticPairingEnabled(true);
        identity.clientAccount->setAutomaticPairingEnabled(true);
        FakeDiscoveryService hostDiscovery, clientDiscovery;
        NetworkDriveController host(&hostDiscovery, QHostAddress::LocalHost), client(&clientDiscovery, QHostAddress::LocalHost);
        host.setContainerPath(root.path()); client.setContainerPath(local.path());
        host.setAccountSession(identity.hostAccount.get()); client.setAccountSession(identity.clientAccount.get());
        QTimer announce;
        connect(&announce, &QTimer::timeout, this, [&] { hostDiscovery.announceTo(clientDiscovery); clientDiscovery.announceTo(hostDiscovery); });
        announce.start(100);
        QTRY_VERIFY_WITH_TIMEOUT(client.localPeer()->connected() && host.hosting(), 15000);
        QTRY_VERIFY_WITH_TIMEOUT(!client.busy() && client.currentHost() == QString(64, 'a'), 10000);
        const auto hostFileListed = [&] {
            const auto entries = client.entries();
            return std::any_of(entries.cbegin(), entries.cend(), [](const auto &entry) {
                return entry.toMap().value("name").toString() == QLatin1String("from-host.txt");
            });
        };
        QTRY_VERIFY_WITH_TIMEOUT(hostFileListed(), 10000);
        QSignalSpy saved(&client, &NetworkDriveController::downloadFinished);
        client.downloadToFiles("from-host.txt"); QTRY_COMPARE_WITH_TIMEOUT(saved.size(), 1, 15000);
        QFile copy(local.filePath("Files/from-host.txt")); QVERIFY(copy.open(QIODevice::ReadOnly));
        QCOMPARE(copy.readAll(), QByteArray("private network bytes"));
        // The native Devices view traverses the full logical container through
        // Helper's drive protocol, while legacy Files browsing remains intact.
        client.browseContainer(QString(64, 'a'));
        QTRY_VERIFY_WITH_TIMEOUT(!client.busy(), 30000);
        const auto sections = client.entries(); QCOMPARE(sections.size(), 9);
        QVERIFY(std::any_of(sections.cbegin(), sections.cend(), [](const auto &entry) {
            return entry.toMap().value("name").toString() == QLatin1String("models")
                && entry.toMap().value("directory").toBool();
        }));
        client.browseContainer(QString(64, 'a'), "models");
        QTRY_VERIFY_WITH_TIMEOUT(!client.busy(), 30000);
        const auto models = client.entries();
        QVERIFY(std::any_of(models.cbegin(), models.cend(), [](const auto &entry) {
            return entry.toMap().value("name").toString() == QLatin1String("weights.bin")
                && !entry.toMap().value("directory").toBool();
        }));
        saved.clear(); client.downloadToFiles("models/weights.bin");
        QTRY_COMPARE_WITH_TIMEOUT(saved.size(), 1, 30000);
        QFile copiedModel(local.filePath("Files/weights.bin")); QVERIFY(copiedModel.open(QIODevice::ReadOnly));
        QCOMPARE(copiedModel.readAll(), modelBytes);
        // Exercise the opposite direction through the same authenticated TLS
        // session. The host receives a multi-chunk copy, and an existing name
        // must be rejected without changing either device's original file.
        QVERIFY(client.uploadFiles(QString(64, 'a'), {outgoing.fileName()}));
        QTRY_VERIFY_WITH_TIMEOUT(!client.uploading(), 30000);
        QFile received(root.filePath("Files/to-host.bin")); QVERIFY(received.open(QIODevice::ReadOnly));
        QCOMPARE(received.readAll(), outgoingBytes);
        QVERIFY(client.uploadFiles(QString(64, 'a'), {competing.fileName()}));
        QTRY_VERIFY_WITH_TIMEOUT(!client.uploading(), 30000);
        QVERIFY(client.status().contains("already exists"));
        QVERIFY(collision.open(QIODevice::ReadOnly)); QCOMPARE(collision.readAll(), QByteArray("host original"));
        QVERIFY(competing.open(QIODevice::ReadOnly)); QCOMPARE(competing.readAll(), QByteArray("client original"));
        client.browseContainer(QString(64, 'a'), "../.society-runtime");
        QTRY_VERIFY_WITH_TIMEOUT(!client.busy(), 30000);
        QVERIFY(client.entries().isEmpty()); QVERIFY(client.status().contains("invalid"));
        QVERIFY(preserved.open(QIODevice::ReadOnly)); QCOMPARE(preserved.readAll(), QByteArray("local data"));
        QCOMPARE(iiSocietyContainer::SocietyDrive::open(local.path())->identifier(), ownDrive->identifier());
        QVERIFY(!client.synchronizationAvailable()); // No implicit adoption of another local package.
        QVERIFY(identity.clientAccount->logout()); QTRY_VERIFY(!client.localPeer()->connected());
        QTRY_VERIFY(host.localPeer()->pairedDeviceIds().isEmpty());
        announce.stop(); host.setRuntimeEnabled(false); client.setRuntimeEnabled(false);
    }

    // This opt-in integration case uses independent OS processes and the real
    // system discovery service. Its account and containers belong solely to
    // the fixture; it never opens the user's active account or container.
    void twoDesktopProcessesDiscoverAndTransferOnTheLocalNetwork() {
        if (qEnvironmentVariableIntValue("SOCIETY_TEST_SYSTEM_DISCOVERY") != 1)
            QSKIP("The real LAN test is disabled; set SOCIETY_TEST_SYSTEM_DISCOVERY=1 to run it.");
        const auto role = qEnvironmentVariable("SOCIETY_TEST_NETWORK_PROCESS_ROLE");
        if (!role.isEmpty()) {
            QVERIFY(role == "host" || role == "client" || role == "imposter");
            const auto root = qEnvironmentVariable("SOCIETY_TEST_NETWORK_FIXTURE_ROOT");
            const auto container = qEnvironmentVariable("SOCIETY_TEST_NETWORK_CONTAINER");
            const QUrl origin(qEnvironmentVariable("SOCIETY_TEST_NETWORK_ACCOUNT_ORIGIN"));
            QVERIFY(QDir::isAbsolutePath(root) && QDir::isAbsolutePath(container));
            QVERIFY(origin.host() == "127.0.0.1" && origin.scheme() == "http");
            if (role == "imposter") {
                // The public account scope is deliberately correct, but the
                // process possesses a different private pairing seed. Require
                // positive discovery before checking that it is not trusted.
                const auto scope = qEnvironmentVariable("SOCIETY_TEST_NETWORK_ACCOUNT_SCOPE");
                NearbyDevices imposter(nullptr, QHostAddress::AnyIPv4, nullptr);
                imposter.setIdentity(scope, QString(64, 'c'), "Untrusted fixture", "pc", true);
                imposter.setCredentials(localPairingCredentialsFixture(scope, 'b'), false, QString(64, 'a'));
                QVERIFY(imposter.authenticated());
                const auto hasUnverifiedHost = [&] {
                    const auto rows = imposter.devices();
                    return std::any_of(rows.cbegin(), rows.cend(), [](const auto &value) {
                        const auto row = value.toMap();
                        return row.value("id").toString() == QString(64, 'a') && !row.value("verified").toBool();
                    });
                };
                QTRY_VERIFY_WITH_TIMEOUT(hasUnverifiedHost(), 30000);
                QVERIFY(imposter.connectionHints(QString(64, 'a')).isEmpty());
                QFile ready(QDir(root).filePath("imposter-ready"));
                QVERIFY(ready.open(QIODevice::WriteOnly)); QCOMPARE(ready.write("ready"), qint64(5)); ready.close();
                QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(QDir(root).filePath("imposter-rejected")), 30000);
                QVERIFY(!imposter.hasIncoming());
                return;
            }
            MemorySessionStore store;
            AccountController account(origin, &store, nullptr);
            auto device = account.manager()->deviceInfo();
            device["id"] = QString(64, role == "host" ? 'a' : 'b');
            QVERIFY(account.manager()->setDeviceInfo(device));
            QSignalSpy restored(&account, &AccountController::pairingStateRestored);
            QVERIFY(account.login("builder@example.com", "FixtureOnly1!"));
            QTRY_VERIFY_WITH_TIMEOUT(account.signedIn() && !account.busy() && !restored.isEmpty(), 15000);
            account.setAutomaticPairingEnabled(true);
            account.requestPairingCredentials();
            QTRY_VERIFY_WITH_TIMEOUT(!account.pairingCredentials().isEmpty(), 15000);
            NetworkDriveController network;
            network.setContainerPath(container);
            network.setAccountSession(&account);
            if (role == "host") {
                QFile ready(QDir(root).filePath("host-ready"));
                QVERIFY(ready.open(QIODevice::WriteOnly));
                QCOMPARE(ready.write("ready"), qint64(5)); ready.close();
                QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(QDir(root).filePath("imposter-ready")), 30000);
                const auto hasUnverifiedImposter = [&] {
                    const auto rows = network.nearbyDevices();
                    return std::any_of(rows.cbegin(), rows.cend(), [](const auto &value) {
                        const auto row = value.toMap();
                        return row.value("id").toString() == QString(64, 'c') && !row.value("verified").toBool();
                    });
                };
                QTRY_VERIFY_WITH_TIMEOUT(hasUnverifiedImposter(), 30000);
                QTest::qWait(2000); // Allow the automatic pairing timer to run.
                QVERIFY(!network.hosting() && network.localPeer()->pairedDeviceIds().isEmpty());
                QFile rejected(QDir(root).filePath("imposter-rejected"));
                QVERIFY(rejected.open(QIODevice::WriteOnly));
                QCOMPARE(rejected.write("rejected"), qint64(8)); rejected.close();
                QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(QDir(root).filePath("stop-host")), 120000);
                network.setRuntimeEnabled(false);
                return;
            }
            QTRY_VERIFY_WITH_TIMEOUT(network.localPeer()->connected(), 45000);
            QTRY_VERIFY_WITH_TIMEOUT(!network.busy() && network.currentHost() == QString(64, 'a'), 30000);
            network.browseContainer(QString(64, 'a'), "models");
            QTRY_VERIFY_WITH_TIMEOUT(!network.busy(), 30000);
            const auto entries = network.entries();
            QVERIFY(std::any_of(entries.cbegin(), entries.cend(), [](const auto &entry) {
                return entry.toMap().value("name").toString() == "from-host.bin";
            }));
            QSignalSpy saved(&network, &NetworkDriveController::downloadFinished);
            network.downloadToFiles("models/from-host.bin");
            QTRY_COMPARE_WITH_TIMEOUT(saved.size(), 1, 30000);
            QFile incoming(QDir(container).filePath("Files/from-host.bin"));
            QVERIFY(incoming.open(QIODevice::ReadOnly)); QCOMPARE(incoming.readAll(), QByteArray(700123, 'h'));
            QVERIFY(network.uploadFiles(QString(64, 'a'), {QDir(container).filePath("Files/to-host.bin")}));
            QTRY_VERIFY_WITH_TIMEOUT(!network.uploading(), 30000);
            network.setRuntimeEnabled(false);
            return;
        }

        QTemporaryDir fixture(SOCIETY_TEST_DIRECTORY "/private-processes-XXXXXX"); QVERIFY(fixture.isValid());
        const auto hostContainer = fixture.filePath("host.societycontainer");
        const auto clientContainer = fixture.filePath("client.societycontainer");
        QVERIFY(QDir().mkpath(hostContainer) && QDir().mkpath(clientContainer));
        QVERIFY(iiSocietyContainer::SocietyDrive::create(hostContainer));
        QVERIFY(iiSocietyContainer::SocietyDrive::create(clientContainer));
        QFile source(QDir(hostContainer).filePath("Models/from-host.bin"));
        QVERIFY(source.open(QIODevice::WriteOnly)); QCOMPARE(source.write(QByteArray(700123, 'h')), qint64(700123)); source.close();
        QFile outgoing(QDir(clientContainer).filePath("Files/to-host.bin"));
        QVERIFY(outgoing.open(QIODevice::WriteOnly)); QCOMPARE(outgoing.write(QByteArray(700123, 'c')), qint64(700123)); outgoing.close();
        AccountServer authority; QVERIFY(authority.server.listen(QHostAddress::LocalHost));
        QVERIFY(registerFixtureContainer(authority, hostContainer, QString(64, 'a')));
        auto environment = QProcessEnvironment::systemEnvironment();
        environment.insert("SOCIETY_TEST_ACCOUNT_DISCOVERY", "1");
        environment.insert("SOCIETY_TEST_NETWORK_FIXTURE_ROOT", fixture.path());
        environment.insert("SOCIETY_TEST_NETWORK_ACCOUNT_ORIGIN", authority.url().toString());
        environment.insert("SOCIETY_TEST_NETWORK_ACCOUNT_SCOPE", authority.scope());
        QProcess host, client, imposter;
        const auto stop = [](QProcess &process) {
            if (process.state() == QProcess::NotRunning) return;
            process.kill(); process.waitForFinished(5000);
        };
        const auto cleanup = qScopeGuard([&] { stop(client); stop(imposter); stop(host); });
        environment.insert("SOCIETY_TEST_NETWORK_PROCESS_ROLE", "host");
        environment.insert("SOCIETY_TEST_NETWORK_CONTAINER", hostContainer);
        host.setProcessEnvironment(environment);
        host.start(QCoreApplication::applicationFilePath(), {"twoDesktopProcessesDiscoverAndTransferOnTheLocalNetwork"});
        QVERIFY(host.waitForStarted(10000));
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(fixture.filePath("host-ready")) || host.state() == QProcess::NotRunning, 30000);
        QVERIFY2(host.state() == QProcess::Running, host.readAllStandardOutput().constData());
        environment.insert("SOCIETY_TEST_NETWORK_PROCESS_ROLE", "imposter");
        environment.insert("SOCIETY_TEST_NETWORK_CONTAINER", clientContainer);
        imposter.setProcessEnvironment(environment);
        imposter.start(QCoreApplication::applicationFilePath(), {"twoDesktopProcessesDiscoverAndTransferOnTheLocalNetwork"});
        QVERIFY(imposter.waitForStarted(10000));
        QTRY_VERIFY_WITH_TIMEOUT(imposter.state() == QProcess::NotRunning, 70000);
        const auto imposterOutput = imposter.readAllStandardOutput() + imposter.readAllStandardError();
        QVERIFY2(imposter.exitStatus() == QProcess::NormalExit && imposter.exitCode() == 0, imposterOutput.constData());
        QVERIFY2(host.state() == QProcess::Running, host.readAllStandardOutput().constData());
        environment.insert("SOCIETY_TEST_NETWORK_PROCESS_ROLE", "client");
        environment.insert("SOCIETY_TEST_NETWORK_CONTAINER", clientContainer);
        client.setProcessEnvironment(environment);
        client.start(QCoreApplication::applicationFilePath(), {"twoDesktopProcessesDiscoverAndTransferOnTheLocalNetwork"});
        QVERIFY(client.waitForStarted(10000));
        QTRY_VERIFY_WITH_TIMEOUT(client.state() == QProcess::NotRunning, 110000);
        const auto clientOutput = client.readAllStandardOutput() + client.readAllStandardError();
        QVERIFY2(client.exitStatus() == QProcess::NormalExit && client.exitCode() == 0, clientOutput.constData());
        QFile received(QDir(hostContainer).filePath("Files/to-host.bin"));
        QVERIFY(received.open(QIODevice::ReadOnly)); QCOMPARE(received.readAll(), QByteArray(700123, 'c'));
        QFile finished(fixture.filePath("stop-host"));
        QVERIFY(finished.open(QIODevice::WriteOnly)); QCOMPARE(finished.write("stop"), qint64(4)); finished.close();
        QTRY_VERIFY_WITH_TIMEOUT(host.state() == QProcess::NotRunning, 15000);
        const auto hostOutput = host.readAllStandardOutput() + host.readAllStandardError();
        QVERIFY2(host.exitStatus() == QProcess::NormalExit && host.exitCode() == 0, hostOutput.constData());
    }

    // Exercise the actual daemon entry point, account registration, ownership,
    // real discovery and TLS with a separate client process. Credentials and
    // every writable path are fixture-owned and never refer to the live host.
    void daemonHostsContainerForSeparateDesktopProcess() {
#ifndef SOCIETY_NETWORK_TEST_DAEMON
        QSKIP("The desktop daemon is unavailable on this platform.");
#else
        if (qEnvironmentVariableIntValue("SOCIETY_TEST_SYSTEM_DISCOVERY") != 1)
            QSKIP("The real LAN test is disabled; set SOCIETY_TEST_SYSTEM_DISCOVERY=1 to run it.");
        if (qEnvironmentVariable("SOCIETY_TEST_DAEMON_PROCESS_ROLE") == "client") {
            const auto root = qEnvironmentVariable("SOCIETY_TEST_DAEMON_FIXTURE_ROOT");
            const auto container = qEnvironmentVariable("SOCIETY_TEST_DAEMON_CLIENT_CONTAINER");
            const auto hostId = qEnvironmentVariable("SOCIETY_TEST_DAEMON_HOST_ID");
            const QUrl origin(qEnvironmentVariable("SOCIETY_TEST_DAEMON_ACCOUNT_ORIGIN"));
            QVERIFY(QDir::isAbsolutePath(root) && QDir::isAbsolutePath(container));
            QVERIFY(origin.host() == "127.0.0.1" && origin.scheme() == "http" && hostId.size() == 64);
            MemorySessionStore store;
            AccountController account(origin, &store, nullptr);
            auto device = account.manager()->deviceInfo();
            device["id"] = QString(64, hostId == QString(64, 'b') ? 'c' : 'b');
            QVERIFY(account.manager()->setDeviceInfo(device));
            QSignalSpy restored(&account, &AccountController::pairingStateRestored);
            QVERIFY(account.login("builder@example.com", "FixtureOnly1!"));
            QTRY_VERIFY_WITH_TIMEOUT(account.signedIn() && !account.busy() && !restored.isEmpty(), 15000);
            account.setAutomaticPairingEnabled(true);
            account.requestPairingCredentials();
            QTRY_VERIFY_WITH_TIMEOUT(!account.pairingCredentials().isEmpty(), 15000);
            NetworkDriveController network;
            network.setContainerPath(container);
            network.setAccountSession(&account);
            QTRY_VERIFY_WITH_TIMEOUT(network.localPeer()->connected(), 45000);
            QTRY_VERIFY_WITH_TIMEOUT(!network.busy() && network.currentHost() == hostId, 30000);
            network.browseContainer(hostId, "models");
            QTRY_VERIFY_WITH_TIMEOUT(!network.busy(), 30000);
            const auto entries = network.entries();
            QVERIFY(std::any_of(entries.cbegin(), entries.cend(), [](const auto &entry) {
                return entry.toMap().value("name").toString() == "daemon-source.bin";
            }));
            QSignalSpy saved(&network, &NetworkDriveController::downloadFinished);
            network.downloadToFiles("models/daemon-source.bin");
            QTRY_COMPARE_WITH_TIMEOUT(saved.size(), 1, 30000);
            QFile incoming(QDir(container).filePath("Files/daemon-source.bin"));
            QVERIFY(incoming.open(QIODevice::ReadOnly)); QCOMPARE(incoming.readAll(), QByteArray(700123, 'd'));
            QVERIFY(network.uploadFiles(hostId, {QDir(container).filePath("Files/client-source.bin")}));
            QTRY_VERIFY_WITH_TIMEOUT(!network.uploading(), 30000);
            QFile finished(QDir(root).filePath("client-finished"));
            QVERIFY(finished.open(QIODevice::WriteOnly)); QCOMPARE(finished.write("done"), qint64(4)); finished.close();
            QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(QDir(root).filePath("release-client")), 30000);
            network.setRuntimeEnabled(false);
            return;
        }

        QTemporaryDir fixture(SOCIETY_TEST_DIRECTORY "/daemon-private-network-XXXXXX"); QVERIFY(fixture.isValid());
        const auto hostContainer = fixture.filePath("host.societycontainer");
        const auto clientContainer = fixture.filePath("client.societycontainer");
        QVERIFY(QDir().mkpath(hostContainer) && QDir().mkpath(clientContainer));
        QVERIFY(iiSocietyContainer::SocietyDrive::create(hostContainer));
        QVERIFY(iiSocietyContainer::SocietyDrive::create(clientContainer));
        QFile source(QDir(hostContainer).filePath("Models/daemon-source.bin"));
        QVERIFY(source.open(QIODevice::WriteOnly)); QCOMPARE(source.write(QByteArray(700123, 'd')), qint64(700123)); source.close();
        QFile outgoing(QDir(clientContainer).filePath("Files/client-source.bin"));
        QVERIFY(outgoing.open(QIODevice::WriteOnly)); QCOMPARE(outgoing.write(QByteArray(700123, 'c')), qint64(700123)); outgoing.close();
        AccountServer authority; QVERIFY(authority.server.listen(QHostAddress::LocalHost));
        const auto loginPath = fixture.filePath("fixture-login.json");
        QFile login(loginPath); QVERIFY(login.open(QIODevice::WriteOnly));
        QVERIFY(login.write("{\"email\":\"builder@example.com\",\"password\":\"FixtureOnly1!\"}") > 0); login.close();
        QVERIFY(QFile::setPermissions(loginPath, QFileDevice::ReadOwner | QFileDevice::WriteOwner));
        const auto runtime = QDir(hostContainer).filePath(".society-runtime"); QVERIFY(QDir().mkpath(runtime));
        const auto statusPath = QDir(runtime).filePath("fixture-status.json");
        auto environment = QProcessEnvironment::systemEnvironment();
        environment.insert("SOCIETY_TEST_OUTPUT_DIR", fixture.path());
        environment.insert("SOCIETY_JOB_STATE_ROOT", fixture.filePath("jobs"));
        environment.insert("SOCIETY_STORAGE_SETTINGS_PATH", fixture.filePath("storage.json"));
        environment.insert("SOCIETY_CONTAINER_PATH", hostContainer);
        environment.insert("SOCIETY_ACCOUNT_URL", authority.url().toString());
        environment.remove("SOCIETY_LOCAL_BROKER_DIR");
        // This daemon uses the explicit fixture login rather than a session
        // store. Its production discovery path must remain enabled.
        environment.remove("SOCIETY_DISABLE_SESSION_RESTORE");
        QProcess daemon, client;
        const auto stop = [](QProcess &process) {
            if (process.state() == QProcess::NotRunning) return;
            process.terminate();
            if (!process.waitForFinished(4000)) { process.kill(); process.waitForFinished(4000); }
        };
        const auto cleanup = qScopeGuard([&] { stop(client); stop(daemon); });
        daemon.setProcessEnvironment(environment);
        daemon.start(QStringLiteral(SOCIETY_NETWORK_TEST_DAEMON), {"--sync", "--container", hostContainer,
            "--login-file", loginPath, "--account-url", authority.url().toString(),
            "--status-file", statusPath, "--exit-after-ms", "150000"});
        QVERIFY(daemon.waitForStarted(10000));
        const auto daemonState = [&] {
            QFile file(statusPath);
            return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject{};
        };
        const auto daemonReady = [&] {
            const auto status = daemonState();
            const auto registered = authority.profile.value("societyContainerDrive").toObject();
            return status.value("signedIn").toBool() && status.value("ownsNetwork").toBool()
                && status.value("containerReady").toBool() && registered.value("hostDeviceId").toString().size() == 64;
        };
        QTRY_VERIFY_WITH_TIMEOUT(daemonReady() || daemon.state() == QProcess::NotRunning, 40000);
        const auto daemonOutput = daemon.readAllStandardOutput() + daemon.readAllStandardError();
        QVERIFY2(daemonReady(), daemonOutput.constData());
        const auto hostId = authority.profile.value("societyContainerDrive").toObject().value("hostDeviceId").toString();
        QCOMPARE(authority.profile.value("societyContainerDrive").toObject().value("containerId").toString(),
                 iiSocietyContainer::SocietyDrive::open(hostContainer)->identifier());
        environment.insert("SOCIETY_TEST_DAEMON_PROCESS_ROLE", "client");
        environment.insert("SOCIETY_TEST_DAEMON_FIXTURE_ROOT", fixture.path());
        environment.insert("SOCIETY_TEST_DAEMON_CLIENT_CONTAINER", clientContainer);
        environment.insert("SOCIETY_TEST_DAEMON_HOST_ID", hostId);
        environment.insert("SOCIETY_TEST_DAEMON_ACCOUNT_ORIGIN", authority.url().toString());
        environment.insert("SOCIETY_TEST_ACCOUNT_DISCOVERY", "1");
        client.setProcessEnvironment(environment);
        client.start(QCoreApplication::applicationFilePath(), {"daemonHostsContainerForSeparateDesktopProcess"});
        QVERIFY(client.waitForStarted(10000));
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(fixture.filePath("client-finished")) || client.state() == QProcess::NotRunning, 100000);
        const auto clientOutput = client.readAllStandardOutput() + client.readAllStandardError();
        QVERIFY2(QFileInfo::exists(fixture.filePath("client-finished")), clientOutput.constData());
        QTRY_VERIFY_WITH_TIMEOUT(daemonState().value("hosting").toBool() && daemonState().value("connected").toBool(), 10000);
        QFile received(QDir(hostContainer).filePath("Files/client-source.bin"));
        QVERIFY(received.open(QIODevice::ReadOnly)); QCOMPARE(received.readAll(), QByteArray(700123, 'c'));
        QFile release(fixture.filePath("release-client"));
        QVERIFY(release.open(QIODevice::WriteOnly)); QCOMPARE(release.write("release"), qint64(7)); release.close();
        QTRY_VERIFY_WITH_TIMEOUT(client.state() == QProcess::NotRunning, 15000);
        const auto remainingOutput = client.readAllStandardOutput() + client.readAllStandardError();
        QVERIFY2(client.exitStatus() == QProcess::NormalExit && client.exitCode() == 0, remainingOutput.constData());
        QVERIFY(daemon.state() == QProcess::Running);
#endif
    }

    void secondDesktopCanUseAnAccountRelay() {
        QTemporaryDir root(SOCIETY_TEST_DIRECTORY "/relay-desktop-host-XXXXXX.societycontainer");
        QTemporaryDir local(SOCIETY_TEST_DIRECTORY "/relay-desktop-client-XXXXXX.societycontainer");
        QVERIFY(iiSocietyContainer::SocietyDrive::create(root.path()));
        QVERIFY(iiSocietyContainer::SocietyDrive::create(local.path()));
        QFile source(root.filePath("Files/relay.txt")); QVERIFY(source.open(QIODevice::WriteOnly)); source.write("relay bytes"); source.close();
        AuthenticatedNetworkFixture identity; QVERIFY(identity.start(root.path()));
        RelayServer relay([&](const auto &, AuthCompletion done) { done({identity.principal(), QDateTime::currentDateTimeUtc().addSecs(60)}); });
        QVERIFY(relay.listen(iiWebServer::Address::loopback()));
        PeerOptions options; options.relayUrl = QUrl(QString("ws://127.0.0.1:%1").arg(relay.port()));
        options.credential = "alice"; options.peerId = QString(64, 'a'); options.name = "Host"; options.localEnabled = false;
        NetworkDriveController host, client;
        host.setContainerPath(root.path()); client.setContainerPath(local.path());
        host.setAccountSession(identity.hostAccount.get()); client.setAccountSession(identity.clientAccount.get());
        QVERIFY(host.startSession(options)); options.peerId = QString(64, 'b'); options.name = "Client";
        QVERIFY(client.startSession(options));
        QTRY_VERIFY_WITH_TIMEOUT(host.hosting() && client.connected(), 10000);
        QTRY_COMPARE_WITH_TIMEOUT(client.hosts().size(), 1, 10000);
        client.browse(QString(64, 'a')); QTRY_VERIFY(!client.busy());
        QCOMPARE(client.entries().size(), 1);
        QCOMPARE(client.entries().first().toMap().value("name").toString(), QString("relay.txt"));
        QCOMPARE(client.transport(), QString("remote"));
        client.browseContainer(QString(64, 'a'));
        QTRY_VERIFY_WITH_TIMEOUT(!client.busy(), 30000);
        QCOMPARE(client.entries().size(), 9);
        client.browseContainer(QString(64, 'a'), "files");
        QTRY_VERIFY_WITH_TIMEOUT(!client.busy(), 30000);
        QCOMPARE(client.entries().size(), 1);
        QCOMPARE(client.entries().first().toMap().value("name").toString(), QString("relay.txt"));
        client.disconnectSession(); host.disconnectSession();
    }

    // A locally selected independent package must not become an account host or replica.
    void differentLocalContainerDoesNotJoinAccountSynchronization() {
        const auto previousDiscovery = qgetenv("SOCIETY_TEST_ACCOUNT_DISCOVERY");
        const auto previousPhotos = qgetenv("SOCIETY_DISABLE_PHOTOS");
        qputenv("SOCIETY_TEST_ACCOUNT_DISCOVERY", "1");
        qunsetenv("SOCIETY_DISABLE_PHOTOS");
        const auto restore = qScopeGuard([&] {
            if (previousDiscovery.isNull()) qunsetenv("SOCIETY_TEST_ACCOUNT_DISCOVERY");
            else qputenv("SOCIETY_TEST_ACCOUNT_DISCOVERY", previousDiscovery);
            if (previousPhotos.isNull()) qunsetenv("SOCIETY_DISABLE_PHOTOS");
            else qputenv("SOCIETY_DISABLE_PHOTOS", previousPhotos);
        });
        QTemporaryDir registered(SOCIETY_TEST_DIRECTORY "/network-registered-XXXXXX.societycontainer");
        QTemporaryDir selected(SOCIETY_TEST_DIRECTORY "/network-independent-XXXXXX.societycontainer");
        QVERIFY(iiSocietyContainer::SocietyDrive::create(registered.path()));
        QVERIFY(iiSocietyContainer::SocietyDrive::create(selected.path()));
        AuthenticatedNetworkFixture identity; QVERIFY(identity.start(registered.path(), true));
        NetworkDriveController network(nullptr, QHostAddress::LocalHost);
        network.setContainerPath(registered.path());
        network.setAccountSession(identity.hostAccount.get());
        QVERIFY(network.startLocalHost());
        QTRY_VERIFY(network.hosting());

        network.setContainerPath(selected.path());
        QTRY_VERIFY(!network.hosting());
        QVERIFY(!network.startLocalHost());
        QTRY_VERIFY(network.synchronizationStatus().contains("different"));
        QVERIFY(!network.synchronizationAvailable());
        QVERIFY(!QFileInfo::exists(selected.filePath(".society-sync")));
        auto *photos = qobject_cast<iiPhotoLibrary::PhotoController *>(network.photos());
        QVERIFY(photos && photos->active());
        QVERIFY(!photos->handle("untrusted-peer", {{"op", "society.photos"}}).value("ok").toBool());
        QCOMPARE(identity.authority.profile.value("societyContainerDrive").toObject().value("imagePath").toString(), registered.path());

        // A later authoritative registration of this package restores normal hosting.
        QVERIFY(registerFixtureContainer(identity.authority, selected.path(), QString(64, 'a')));
        bool refreshStarted = false;
        QTRY_VERIFY(refreshStarted || (refreshStarted = identity.hostAccount->manager()->refreshContainerDrive()));
        const auto selectedId = iiSocietyContainer::SocietyDrive::open(selected.path())->identifier();
        QTRY_COMPARE(identity.hostAccount->manager()->account()->societyContainerDrive().value("containerId").toString(), selectedId);
        QVERIFY(network.startLocalHost());
        QTRY_VERIFY(network.hosting());
        network.disconnectSession();
    }

    void finalShutdownStopsAndCannotRestartTheNetworkRuntime() {
        NetworkDriveController network;
        QVERIFY(network.runtimeEnabled());
        QElapsedTimer elapsed; elapsed.start();
        network.shutdownForProcessExit();
        QVERIFY2(elapsed.elapsed() < 1000, "Final shutdown waited for the synchronization worker");
        QVERIFY(!network.runtimeEnabled());
        network.shutdownForProcessExit();
        network.setRuntimeEnabled(true);
        QVERIFY(!network.runtimeEnabled());
    }
    void downloadsRequireSelectedContainerFiles_data() {
        QTest::addColumn<QString>("location");
        for (const auto &location : {"no-container", "external-file", "external-folder", "other-container",
                 "package-root", "models", "runtime", "files-root", "files-relative", "non-local", "existing-file"})
            QTest::newRow(location) << QString::fromLatin1(location);
#ifdef Q_OS_UNIX
        QTest::newRow("redirected-file") << QStringLiteral("redirected-file");
        QTest::newRow("redirected-directory") << QStringLiteral("redirected-directory");
#endif
    }
    void downloadsRequireSelectedContainerFiles() {
        QFETCH(QString, location);
        QTemporaryDir container(SOCIETY_TEST_DIRECTORY "/network-boundary-XXXXXX.societycontainer");
        QTemporaryDir other(SOCIETY_TEST_DIRECTORY "/network-other-XXXXXX.societycontainer");
        QTemporaryDir outside(SOCIETY_TEST_DIRECTORY "/network-outside-XXXXXX");
        QVERIFY(iiSocietyContainer::SocietyDrive::create(container.path()));
        QVERIFY(iiSocietyContainer::SocietyDrive::create(other.path()));
        QFile original(outside.filePath("original.txt")); QVERIFY(original.open(QIODevice::WriteOnly));
        original.write("original outside content"); original.close();
        QFile existing(container.filePath("Files/existing.txt")); QVERIFY(existing.open(QIODevice::WriteOnly));
        existing.write("existing user file"); existing.close();
        QUrl destination;
        if (location == "external-file") destination = QUrl::fromLocalFile(original.fileName());
        else if (location == "external-folder") destination = QUrl::fromLocalFile(outside.filePath("new/folder/file.txt"));
        else if (location == "other-container") destination = QUrl::fromLocalFile(other.filePath("Files/file.txt"));
        else if (location == "package-root") destination = QUrl::fromLocalFile(container.filePath("file.txt"));
        else if (location == "models") destination = QUrl::fromLocalFile(container.filePath("Models/file.txt"));
        else if (location == "runtime") destination = QUrl::fromLocalFile(container.filePath(".society-runtime/file.txt"));
        else if (location == "files-root") destination = QUrl::fromLocalFile(container.filePath("Files"));
        else if (location == "files-relative") destination = QUrl::fromLocalFile("file.txt");
        else if (location == "non-local") destination = QUrl("https://example.invalid/file.txt");
        else if (location == "existing-file") destination = QUrl::fromLocalFile(existing.fileName());
#ifdef Q_OS_UNIX
        else if (location == "redirected-file") {
            QVERIFY(QFile::link(original.fileName(), container.filePath("Files/link.txt")));
            destination = QUrl::fromLocalFile(container.filePath("Files/link.txt"));
        } else if (location == "redirected-directory") {
            QVERIFY(QFile::link(outside.path(), container.filePath("Files/link")));
            destination = QUrl::fromLocalFile(container.filePath("Files/link/file.txt"));
        }
#endif
        else destination = QUrl::fromLocalFile(container.filePath("Files/file.txt"));
        MobileNetworkDevice client;
        if (location != "no-container") client.setContainerPath(container.path());
        QSignalSpy saved(&client, &NetworkDriveController::downloadFinished);
        client.download("remote.txt", destination);
        QVERIFY(!client.busy()); QCOMPARE(saved.size(), 0);
        QCOMPARE(client.status(), location == "no-container"
            ? QString("Open a Society container before saving files.")
            : location == "existing-file" ? QString("Downloaded files cannot replace an existing file.")
            : QString("Save downloaded files inside this container's Files."));
        QVERIFY(original.open(QIODevice::ReadOnly)); QCOMPARE(original.readAll(), QByteArray("original outside content"));
        QVERIFY(existing.open(QIODevice::ReadOnly)); QCOMPARE(existing.readAll(), QByteArray("existing user file"));
        QVERIFY(!QFileInfo::exists(outside.filePath("new")));
        QVERIFY(!QFileInfo::exists(outside.filePath("file.txt")));
        QVERIFY(!QFileInfo::exists(other.filePath("Files/file.txt")));
        QVERIFY(!QFileInfo::exists(container.filePath("file.txt")));
        QVERIFY(!QFileInfo::exists(container.filePath("Models/file.txt")));
        QVERIFY(!QFileInfo::exists(container.filePath(".society-runtime/file.txt")));
        QVERIFY(!QFileInfo::exists(container.filePath("Files/file.txt")));
    }
    void photosUsesSdkAndKeepsLegacyDisableSwitch() {
        NetworkDriveController network;
        auto *photos = qobject_cast<iiPhotoLibrary::PhotoController *>(network.photos());
        QVERIFY(photos);
        QCOMPARE(photos->parent(), &network);
        QTemporaryDir root(SOCIETY_TEST_DIRECTORY "/photo-sdk-XXXXXX.societycontainer");
        QVERIFY(iiSocietyContainer::SocietyDrive::create(root.path()));
        const auto previous = qgetenv("SOCIETY_DISABLE_PHOTOS");
        qputenv("SOCIETY_DISABLE_PHOTOS", "1");
        network.setContainerPath(root.path());
        network.disconnectSession();
        const bool active = photos->active();
        if (previous.isNull()) qunsetenv("SOCIETY_DISABLE_PHOTOS"); else qputenv("SOCIETY_DISABLE_PHOTOS", previous);
        QVERIFY(!active);
        QVERIFY(!photos->handle("untrusted-peer", {{"op", "society.photos"}}).value("ok").toBool());
    }
    void manualPairingDoesNotAuthorizeRemoteImageGeneration() {
        QTemporaryDir root(SOCIETY_TEST_DIRECTORY "/network-local-only-XXXXXX.societycontainer");
        QVERIFY(iiSocietyContainer::SocietyDrive::create(root.path()));
        AuthenticatedNetworkFixture identity; QVERIFY(identity.start(root.path(), true));
        NetworkDriveController society(nullptr, QHostAddress::LocalHost);
        society.setContainerPath(root.path()); society.setAccountSession(identity.hostAccount.get());
        QVERIFY(society.startLocalHost());
        LanPeer client;
        const auto proof = identity.clientAccount->pairingCredentials();
        client.setPairingAuthentication([proof](const auto &context) { return SocietyPairingCredentials::sign(proof, context); },
            [proof](const auto &context, const auto &signature) { return SocietyPairingCredentials::verify(proof, context, signature); });
        QVERIFY(client.join(society.localPeer()->createOffer(), QString(64, 'b'), "Society test client"));
        QTRY_VERIFY2(client.connected(), qPrintable(client.errorString()));
        QSignalSpy replies(&client, &LanPeer::completed);
        // The host identity is carried by the established local connection.
        const auto peers = client.peers();
        QVERIFY(!peers.isEmpty());
        const auto id = client.request(peers.first().toObject().value("peerId").toString(),
                                      {{"op", "society.generation"}, {"schema", 1}, {"action", "submit"}});
        QVERIFY(!id.isEmpty());
        QTRY_VERIFY(!replies.isEmpty());
        QVERIFY(!replies.first()[1].toJsonObject().value("ok").toBool());
        QCOMPARE(replies.first()[1].toJsonObject().value("error").toString(), QString("generation_host_not_authorized"));
        client.stop();
        society.disconnectSession();
    }
    void desktopRoleIsFixedAndHostsWithoutASetting_data() {
        QTest::addColumn<bool>("local");
        QTest::newRow("local") << true;
        QTest::newRow("remote") << false;
    }
    void desktopRoleIsFixedAndHostsWithoutASetting() {
        QFETCH(bool, local);
        QTemporaryDir root(SOCIETY_TEST_DIRECTORY "/network-role-XXXXXX.societycontainer");
        QVERIFY(iiSocietyContainer::SocietyDrive::create(root.path()));
        QFile source(root.filePath("Files/shared.txt")); QVERIFY(source.open(QIODevice::WriteOnly));
        source.write("shared"); source.close();
        AuthenticatedNetworkFixture identity; QVERIFY(identity.start(root.path()));
        RelayServer relay([&](const auto &, AuthCompletion done) { done({identity.principal(), QDateTime::currentDateTimeUtc().addSecs(60)}); });
        QVERIFY(relay.listen(iiWebServer::Address::loopback()));
        PeerOptions o; o.relayUrl = QUrl(QString("ws://127.0.0.1:%1").arg(relay.port()));
        o.credential = "alice"; o.peerId = QString(64, 'a'); o.name = "Desktop";
        o.localEnabled = local; o.localHostingEnabled = local;
        o.hostFiles = false; // Caller options cannot demote the desktop role.
        o.listenAddress = iiWebServer::Address::loopback();
        NetworkDriveController desktop; MobileNetworkDevice client;
        desktop.setAccountSession(identity.hostAccount.get()); client.setAccountSession(identity.clientAccount.get());
        QCOMPARE(desktop.mode(), NetworkDriveController::HostMode);
        const auto role = desktop.metaObject()->property(desktop.metaObject()->indexOfProperty("mode"));
        QVERIFY(role.isConstant()); QVERIFY(!role.isWritable());
        QVERIFY(!desktop.setProperty("mode", NetworkDriveController::ClientMode));
        QCOMPARE(desktop.mode(), NetworkDriveController::HostMode);
        desktop.setContainerPath(root.path()); QVERIFY(desktop.startSession(o));
        o.peerId = QString(64, 'b'); QVERIFY(client.startSession(o));
        QTRY_VERIFY(desktop.hosting() && client.connected());
        QTRY_COMPARE(client.hosts().size(), 1);
        client.browse(QString(64, 'a')); QTRY_VERIFY(!client.busy());
        QCOMPARE(client.entries().size(), 1);
        QCOMPARE(client.transport(), local ? "local" : "remote");
        desktop.setContainerPath(root.filePath("missing"));
        QVERIFY(!desktop.connected()); QVERIFY(!desktop.hosting());
        QCOMPARE(desktop.mode(), NetworkDriveController::HostMode);
        desktop.setContainerPath(root.path()); QTRY_VERIFY(desktop.hosting());
        desktop.disconnectSession();
        QVERIFY(!desktop.connected()); QCOMPARE(desktop.mode(), NetworkDriveController::HostMode);
    }
    // A different local writer can create the chosen name while network I/O
    // is in progress. That writer's completed file must never be replaced.
    void concurrentDestinationCreationIsPreserved() {
        QTemporaryDir root(SOCIETY_TEST_DIRECTORY "/network-collision-XXXXXX.societycontainer");
        QVERIFY(iiSocietyContainer::SocietyDrive::create(root.path()));
        QFile source(root.filePath("Files/source")); QVERIFY(source.open(QIODevice::WriteOnly));
        QCOMPARE(source.write(QByteArray(700000, 'a')), qint64(700000)); source.close();
        const auto target = root.filePath("Files/downloaded");
        AuthenticatedNetworkFixture identity; QVERIFY(identity.start(root.path()));
        RelayServer relay([&](const auto &, AuthCompletion done) { done({identity.principal(), QDateTime::currentDateTimeUtc().addSecs(60)}); });
        QVERIFY(relay.listen(iiWebServer::Address::loopback()));
        PeerOptions options; options.relayUrl = QUrl(QString("ws://127.0.0.1:%1").arg(relay.port()));
        options.credential = "alice"; options.peerId = QString(64, 'a'); options.name = "host";
        options.localEnabled = false; options.service = "com.iisacc.society.files";
        bool collisionCreated = false;
        Peer host; FileShare files(root.filePath("Files"));
        QVERIFY(host.start(options, [&](const auto &, const QJsonObject &request) {
            if (request.value("op") == "read" && !collisionCreated) {
                QFile collision(target);
                if (collision.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
                    collisionCreated = collision.write("other writer") == 12;
                    collision.close();
                }
            }
            return files.handle(request);
        }));
        MobileNetworkDevice client; client.setContainerPath(root.path()); client.setAccountSession(identity.clientAccount.get());
        options.peerId = QString(64, 'b'); QVERIFY(client.startSession(options));
        QTRY_VERIFY(host.isReady() && client.connected()); QTRY_COMPARE(client.hosts().size(), 1);
        client.browse(QString(64, 'a')); QTRY_VERIFY(!client.busy());
        QSignalSpy saved(&client, &NetworkDriveController::downloadFinished);
        client.download("source", QUrl::fromLocalFile(target));
        QTRY_VERIFY_WITH_TIMEOUT(!client.busy(), 15000);
        QVERIFY(collisionCreated); QCOMPARE(saved.size(), 0);
        QFile result(target); QVERIFY(result.open(QIODevice::ReadOnly)); QCOMPARE(result.readAll(), QByteArray("other writer"));
    }

    void changedSourceDoesNotPublishDownload() {
        QTemporaryDir root(SOCIETY_TEST_DIRECTORY "/network-cancel-XXXXXX.societycontainer");
        QVERIFY(iiSocietyContainer::SocietyDrive::create(root.path()));
        QFile source(root.filePath("Files/source")); QVERIFY(source.open(QIODevice::WriteOnly));
        source.write(QByteArray(700000, 'a')); source.close();
        QFile destination(root.filePath("Files/destination")); QVERIFY(destination.open(QIODevice::WriteOnly));
        destination.write("original"); destination.close();
        const auto target = root.filePath("Files/downloaded");
        AuthenticatedNetworkFixture identity; QVERIFY(identity.start());
        RelayServer relay([&](const auto &, AuthCompletion done) { done({identity.principal(), QDateTime::currentDateTimeUtc().addSecs(60)}); });
        QVERIFY(relay.listen(iiWebServer::Address::loopback()));
        PeerOptions o; o.relayUrl = QUrl(QString("ws://127.0.0.1:%1").arg(relay.port()));
        o.credential = "alice"; o.peerId = QString(64, 'a'); o.name = "host"; o.localEnabled = false; o.service = "com.iisacc.society.files";
        Peer host; FileShare files(root.filePath("Files")); int reads = 0;
        QVERIFY(host.start(o, [&](const auto &, const QJsonObject &request) {
            if (request.value("op") == "read" && ++reads == 2) {
                source.open(QIODevice::Append); source.write("changed"); source.close();
            }
            return files.handle(request);
        }));
        MobileNetworkDevice client; client.setContainerPath(root.path()); client.setAccountSession(identity.clientAccount.get()); o.peerId = QString(64, 'b'); QVERIFY(client.startSession(o));
        QTRY_VERIFY(host.isReady() && client.connected()); QTRY_COMPARE(client.hosts().size(), 1);
        client.browse(QString(64, 'a')); QTRY_VERIFY(!client.busy());
        QSignalSpy saved(&client, &NetworkDriveController::downloadFinished);
        client.download("source", QUrl::fromLocalFile(target)); QTRY_VERIFY(!client.busy());
        QCOMPARE(reads, 2); QCOMPARE(saved.size(), 0);
        QCOMPARE(client.status(), "file_changed");
        QVERIFY(!QFileInfo::exists(target));
        QVERIFY(destination.open(QIODevice::ReadOnly)); QCOMPARE(destination.readAll(), QByteArray("original"));
    }
    void containerChangeAndDisconnectCancelDownload_data() {
        QTest::addColumn<bool>("changeContainer");
        QTest::newRow("disconnect") << false;
        QTest::newRow("change-container") << true;
    }
    void containerChangeAndDisconnectCancelDownload() {
        QFETCH(bool, changeContainer);
        QTemporaryDir root(SOCIETY_TEST_DIRECTORY "/network-mode-cancel-XXXXXX.societycontainer");
        QTemporaryDir next(SOCIETY_TEST_DIRECTORY "/network-next-XXXXXX.societycontainer");
        QVERIFY(iiSocietyContainer::SocietyDrive::create(root.path()));
        QVERIFY(iiSocietyContainer::SocietyDrive::create(next.path()));
        QFile source(root.filePath("Files/source")); QVERIFY(source.open(QIODevice::WriteOnly));
        source.write(QByteArray(700000, 'a')); source.close();
        QFile destination(root.filePath("Files/destination")); QVERIFY(destination.open(QIODevice::WriteOnly));
        destination.write("original"); destination.close();
        const auto target = root.filePath("Files/downloaded");
        AuthenticatedNetworkFixture identity; QVERIFY(identity.start(root.path()));
        RelayServer relay([&](const auto &, AuthCompletion done) { done({identity.principal(), QDateTime::currentDateTimeUtc().addSecs(60)}); });
        QVERIFY(relay.listen(iiWebServer::Address::loopback()));
        PeerOptions o; o.relayUrl = QUrl(QString("ws://127.0.0.1:%1").arg(relay.port()));
        o.credential = "alice"; o.peerId = QString(64, 'a'); o.name = "host"; o.localEnabled = false;
        o.service = "com.iisacc.society.files";
        MobileNetworkDevice client; client.setAccountSession(identity.clientAccount.get()); client.setContainerPath(root.path());
        Peer host; FileShare files(root.filePath("Files")); int reads = 0;
        QVERIFY(host.start(o, [&](const auto &, const QJsonObject &request) {
            if (request.value("op") == "read" && ++reads == 2) {
                if (changeContainer) client.setContainerPath(next.path());
                else client.disconnectSession();
            }
            return files.handle(request);
        }));
        o.peerId = QString(64, 'b'); QVERIFY(client.startSession(o));
        QTRY_VERIFY(host.isReady() && client.connected()); QTRY_COMPARE(client.hosts().size(), 1);
        client.browse(QString(64, 'a')); QTRY_VERIFY(!client.busy());
        QSignalSpy saved(&client, &NetworkDriveController::downloadFinished);
        client.download("source", QUrl::fromLocalFile(target));
        QCOMPARE(client.mode(), NetworkDriveController::ClientMode);
        QTRY_COMPARE(reads, 2); QTRY_VERIFY(!client.busy());
        if (changeContainer) { QVERIFY(client.connected()); QCOMPARE(client.containerPath(), next.path()); }
        else QVERIFY(!client.connected());
        QCOMPARE(reads, 2); QCOMPARE(saved.size(), 0);
        QVERIFY(!QFileInfo::exists(target));
        QVERIFY(!QFileInfo::exists(next.filePath("Files/downloaded")));
        QVERIFY(destination.open(QIODevice::ReadOnly)); QCOMPARE(destination.readAll(), QByteArray("original"));
    }
    void societyFilesAcrossLocalAndRemote() {
        for (bool local : {true, false}) {
            AuthenticatedNetworkFixture identity;
            RelayServer relay([&](const auto &credential, AuthCompletion done) { done({credential == "alice" ? identity.principal() : "bob", QDateTime::currentDateTimeUtc().addSecs(60)}); });
            QVERIFY(relay.listen(iiWebServer::Address::loopback()));
            QTemporaryDir root(SOCIETY_TEST_DIRECTORY "/network-drive-XXXXXX.societycontainer"), destination(SOCIETY_TEST_DIRECTORY "/network-download-XXXXXX.societycontainer");
            QVERIFY(iiSocietyContainer::SocietyDrive::create(root.path()));
            QVERIFY(iiSocietyContainer::SocietyDrive::create(destination.path()));
            QVERIFY(identity.start(root.path()));
            const QByteArray bytes(700000, 's'); QFile source(root.filePath("Files/sample.bin"));
            QVERIFY(source.open(QIODevice::WriteOnly)); QCOMPARE(source.write(bytes), bytes.size()); source.close();
            QFile privateFile(root.filePath("Models/private.bin")); QVERIFY(privateFile.open(QIODevice::WriteOnly)); privateFile.write("private"); privateFile.close();
            PeerOptions o; o.relayUrl = QUrl(QString("ws://127.0.0.1:%1").arg(relay.port()));
            o.credential = "alice"; o.peerId = QString(64, 'a'); o.name = "My Society";
            o.localEnabled = local; o.listenAddress = iiWebServer::Address::loopback();
            NetworkDriveController host; MobileNetworkDevice client;
            client.setContainerPath(destination.path());
            host.setAccountSession(identity.hostAccount.get()); client.setAccountSession(identity.clientAccount.get());
            host.setContainerPath(root.path()); QVERIFY(host.startSession(o));
            o.peerId = QString(64, 'b'); QVERIFY(client.startSession(o));
            QTRY_VERIFY(host.connected() && client.connected());
            QTRY_COMPARE(client.hosts().size(), 1);
            QCOMPARE(client.hosts()[0].toMap()["metadata"].toMap()["section"].toString(), "files");
            client.browse(QString(64, 'a')); QTRY_VERIFY(!client.busy());
            QCOMPARE(client.entries().size(), 1); // Only the user-created sample.bin.
            QStringList names;
            for (const auto &entry : client.entries()) names.append(entry.toMap().value("name").toString());
            names.sort();
            QCOMPARE(names, (QStringList{"sample.bin"}));
            QCOMPARE(client.transport(), local ? "local" : "remote");
            QTRY_VERIFY_WITH_TIMEOUT(client.containerReady(), 15000);
            QSignalSpy saved(&client, &NetworkDriveController::downloadFinished);
            const auto target = destination.filePath("Files/sample.bin");
            client.download("sample.bin", QUrl::fromLocalFile(target)); QTRY_COMPARE(saved.size(), 1);
            QFile copy(target); QVERIFY(copy.open(QIODevice::ReadOnly)); QCOMPARE(copy.readAll(), bytes);
            client.download("sample.bin", QUrl::fromLocalFile(destination.filePath("outside/new.bin")));
            QVERIFY(!client.busy()); QCOMPARE(saved.size(), 1);
            QVERIFY(!QFileInfo::exists(destination.filePath("outside")));
            client.downloadToFiles("sample.bin"); QTRY_COMPARE(saved.size(), 2);
            const auto savedPath = saved.last().first().toUrl().toLocalFile();
            QVERIFY(savedPath.startsWith(destination.filePath("Files/")));
            QCOMPARE(savedPath, destination.filePath("Files/sample (2).bin")); // The explicitly downloaded original is preserved.
            QFile extra(savedPath); QVERIFY(extra.open(QIODevice::ReadOnly)); QCOMPARE(extra.readAll(), bytes);
            QFile original(target); QVERIFY(original.open(QIODevice::ReadOnly)); QCOMPARE(original.readAll(), bytes);
            client.browse(QString(64, 'a'), "../Models"); QTRY_VERIFY(!client.busy());
            QVERIFY(client.entries().isEmpty()); QVERIFY(client.status().contains("invalid"));
            host.disconnectSession(); QTRY_VERIFY(client.hosts().isEmpty());
        }
    }
    void replacedContainerAndLogoutStopAccess() {
        QTemporaryDir root(SOCIETY_TEST_DIRECTORY "/network-identity-XXXXXX.societycontainer");
        const auto drive = iiSocietyContainer::SocietyDrive::create(root.path()); QVERIFY(drive);
        AuthenticatedNetworkFixture identity; QVERIFY(identity.start(root.path()));
        RelayServer relay([&](const auto &, AuthCompletion done) { done({identity.principal(), QDateTime::currentDateTimeUtc().addSecs(60)}); });
        QVERIFY(relay.listen(iiWebServer::Address::loopback()));
        PeerOptions o; o.relayUrl = QUrl(QString("ws://127.0.0.1:%1").arg(relay.port()));
        o.credential = "alice"; o.peerId = QString(64, 'a'); o.name = "host"; o.localEnabled = false;
        NetworkDriveController host; MobileNetworkDevice client;
        host.setAccountSession(identity.hostAccount.get()); client.setAccountSession(identity.clientAccount.get());
        host.setContainerPath(root.path()); QVERIFY(host.startSession(o)); o.peerId = QString(64, 'b'); QVERIFY(client.startSession(o));
        QTRY_VERIFY(host.connected() && client.connected()); QTRY_COMPARE(client.hosts().size(), 1);
        QVERIFY(QDir(root.path()).rename("Files", "Files-old")); QVERIFY(QDir(root.path()).mkdir("Files"));
        client.browse(QString(64, 'a')); QTRY_VERIFY(!client.busy()); QVERIFY(client.entries().isEmpty());
        QVERIFY(client.status() != "Files on your device.");
        client.disconnectSession(); QVERIFY(!client.connected()); QVERIFY(client.hosts().isEmpty());
    }
};
QTEST_GUILESS_MAIN(NetworkDriveTests)
#include "tst_networkdrive.moc"
