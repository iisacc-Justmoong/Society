#include "MobileNetworkDevice.h"
#include "Society/Account/AccountController.h"
#include "Society/Network/NetworkDriveController.h"
#include "PairingCredentialsFixture.h"
#include "FakeDiscoveryService.h"
#include "MemorySessionStore.h"
#include <QNetworkReply>
#include "Society/State/GroupSessionStore.h"
#include <QCryptographicHash>
#include <QDir>
#include <QScopeGuard>
#include <iiSocietyHelper>
#include <iiSocietyContainer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkProxy>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QProcess>
#include <QSignalSpy>
#include <QTcpServer>
#include <QLocalSocket>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>
#include "backend/runtime/appbootstrap.h"

#include "AuthenticatedNetworkFixture.h"
#include <algorithm>

class AccountTests : public QObject {
    Q_OBJECT
    void download(const QString &root, const QString &key) {
        iiSocietyContainer::StorageMap map(*iiSocietyContainer::SocietyDrive::open(root));
        QTRY_COMPARE_WITH_TIMEOUT(map.object(key).value("kind").toString(), QString("file"), 30000);
        const auto request = map.request({key}); QVERIFY(!request.isEmpty());
        QTRY_COMPARE_WITH_TIMEOUT(map.requestState(request).value("state").toString(), QString("ready"), 30000);
    }
private slots:
    void linkedAccountQuickViewsAreRegistered()
    {
#if defined(IISDK_IMPORT_IIACCOUNTMANAGER_QUICK)
        QVERIFY(qmlTypeId("iiAccountManager", 1, 0, "AccountViews") >= 0);
#endif
    }
    void societyMountsAccountLicenseInventory() {
        AccountServer server;QVERIFY(server.server.listen(QHostAddress::LocalHost));
        MemorySessionStore localTokens;
        AccountController account(server.url());
        auto* licenses=account.manager()->licenseManager();
        QCOMPARE(licenses,account.manager()->licenseManager());
        licenses->setTrustedKeys({{"fixture-owned-license",QByteArray::fromStdString(license_fixture::public_key())}});
        QVERIFY(licenses->setTokenStore(&localTokens));
        QVERIFY(account.licenses().isEmpty());QVERIFY(!account.refreshLicenses());
        QVERIFY(account.login("builder@example.com","FixtureOnly1!"));QTRY_VERIFY(account.signedIn());
        QCOMPARE(server.licenseRequests,0);QVERIFY(licenses->ensure());
        QTRY_COMPARE(account.licensesCode(),QString("verified"));QCOMPARE(account.licenses().size(),2);
        QVERIFY(licenses->allows("congregation"));QVERIFY(!licenses->allows("vincent"));QVERIFY(!licenses->allows("foreign"));
        QVERIFY(!licenses->authorizationToken().isEmpty());
        auto requests=server.licenseRequests;
        licenses->clear();server.licenseHang=true;QVERIFY(licenses->ensure());
        QTRY_COMPARE(account.licensesCode(),QString("local_token"));
        QCOMPARE(server.licenseRequests,requests);QVERIFY(licenses->allows("congregation"));
        server.licenseHang=false;
        for(auto it=localTokens.values.begin();it!=localTokens.values.end();++it)it.value()="tampered local token";
        licenses->clear();QVERIFY(licenses->ensure());QTRY_COMPARE(account.licensesCode(),QString("verified"));
        QCOMPARE(server.licenseRequests,requests+1);requests=server.licenseRequests;
        QVERIFY(account.startLicenseBroker(0));
        QNetworkAccessManager client;
        auto authorize=[&](QJsonObject input,bool origin=false){
            QNetworkRequest request(account.licenseBrokerUrl());request.setHeader(QNetworkRequest::ContentTypeHeader,"application/json");
            if(origin)request.setRawHeader("Origin","https://foreign.invalid");
            return client.post(request,QJsonDocument(input).toJson(QJsonDocument::Compact));
        };
        QJsonObject input{{"productId","congregation"},{"appId","com.iisacc.congregation.painter"},
            {"subject",account.manager()->sessionBinding().value("subject").toString()},
            {"deviceId",account.manager()->deviceInfo().value("id").toString()},
            {"requestId","fa37a985-5c4d-48e7-8343-82cc7254536f"}};
        auto* reply=authorize(input);QTRY_VERIFY(reply->isFinished());auto answer=QJsonDocument::fromJson(reply->readAll()).object();reply->deleteLater();
        QVERIFY(answer.value("allowed").toBool());QVERIFY(!answer.value("licenseToken").toString().isEmpty());
        QCOMPARE(answer.value("requestId"),input.value("requestId"));QCOMPARE(server.licenseRequests,requests);
        auto retired=input;retired.insert("productId","vincent");retired.insert("appId","com.iisacc.vincent");
        reply=authorize(retired);QTRY_VERIFY(reply->isFinished());QCOMPARE(reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(),400);reply->deleteLater();
        // Unix-domain sockets have short path limits. Keep the fixture under
        // resources, but avoid the long per-CTest output directory name.
        QTemporaryDir localDir(QDir::cleanPath(QStringLiteral(SOCIETY_TEST_RESOURCES) + "/../../.account-XXXXXX"));
        QVERIFY(localDir.isValid());QVERIFY(account.startLocalLicenseBroker(localDir.path()));
        QLocalSocket local;local.connectToServer(account.localLicenseBrokerPath());QVERIFY(local.waitForConnected(2000));
        QJsonObject localInput=input;localInput.remove("subject");const auto localBody=QJsonDocument(localInput).toJson(QJsonDocument::Compact);
        const auto size=quint32(localBody.size());QByteArray frame;frame.append(char(size>>24));frame.append(char(size>>16));frame.append(char(size>>8));frame.append(char(size));
        QCOMPARE(local.write(frame+localBody),qint64(frame.size()+localBody.size()));
        QByteArray response;QTRY_VERIFY_WITH_TIMEOUT((response+=local.readAll()).size()>=4,3000);
        auto* raw=reinterpret_cast<const unsigned char*>(response.constData());const auto responseSize=(quint32(raw[0])<<24)|(quint32(raw[1])<<16)|(quint32(raw[2])<<8)|quint32(raw[3]);
        QTRY_VERIFY_WITH_TIMEOUT((response+=local.readAll()).size()>=int(responseSize+4),3000);
        const auto localAnswer=QJsonDocument::fromJson(response.mid(4)).object();
        QVERIFY(localAnswer.value("allowed").toBool());QVERIFY(!localAnswer.value("licenseToken").toString().isEmpty());
        QCOMPARE(localAnswer.value("requestId"),localInput.value("requestId"));QCOMPARE(server.licenseRequests,requests);
        auto foreign=input;foreign.insert("deviceId",QString(64,'b'));reply=authorize(foreign);QTRY_VERIFY(reply->isFinished());
        QVERIFY(!QJsonDocument::fromJson(reply->readAll()).object().value("allowed").toBool());reply->deleteLater();
        reply=authorize(input,true);QTRY_VERIFY(reply->isFinished());QCOMPARE(reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(),400);reply->deleteLater();
        server.licenseOwned=false;QVERIFY(account.refreshLicenses());
        QTRY_COMPARE(account.licensesCode(),QString("verified"));QVERIFY(!licenses->allows("congregation"));
        reply=authorize(input);QTRY_VERIFY(reply->isFinished());QVERIFY(!QJsonDocument::fromJson(reply->readAll()).object().value("allowed").toBool());reply->deleteLater();
        server.licenseForeign=true;QVERIFY(account.refreshLicenses());QTRY_COMPARE(account.licensesCode(),QString("verification_unavailable"));QVERIFY(account.licenses().isEmpty());
        QVERIFY(account.refreshConnections());QTRY_COMPARE(account.connectionsCode(),QString("verified"));QCOMPARE(account.connections().size(),2);
        QVERIFY(!account.disconnectApp(QString(32,'a')));QVERIFY(!account.disconnectApp(QString(32,'c')));
        QVERIFY(account.disconnectApp(QString(32,'b')));QTRY_COMPARE(account.connections().size(),1);QCOMPARE(server.revokedSession,QString(32,'b'));
        QVERIFY(account.logout());QTRY_VERIFY(!account.signedIn());
        QVERIFY(account.licenses().isEmpty());QVERIFY(account.connections().isEmpty());QCOMPARE(account.licensesCode(),QString("sign_in_required"));
        QVERIFY(licenses->authorizationToken().isEmpty());QTRY_VERIFY(localTokens.values.isEmpty());
    }
    void qrPairingCannotBypassAccountRegistration() {
        QTemporaryDir root(QString(SOCIETY_TEST_DIRECTORY) + "/account-required-XXXXXX.societycontainer");
        QVERIFY(iiSocietyContainer::SocietyDrive::create(root.path()));
        NetworkDriveController host; host.setContainerPath(root.path());
        QVERIFY(!host.startLocalHost());
        QVERIFY(!host.hosting()); QVERIFY(host.localPeer()->qrText().isEmpty());
        QVERIFY(!host.status().isEmpty());
        AccountServer authority; QVERIFY(authority.server.listen(QHostAddress::LocalHost));
        AccountController account(authority.url()); QVERIFY(account.login("builder@example.com", "FixtureOnly1!")); QTRY_VERIFY(account.signedIn());
        host.setAccountSession(&account);
        QVERIFY(!host.startLocalHost()); QVERIFY(!host.hosting());
    }
    void aHostCommitsOfflineWithoutAReplicationPeer_data() {
        QTest::addColumn<bool>("pairingProof");
        QTest::newRow("cached-pairing-proof") << true;
        QTest::newRow("unavailable-pairing-proof") << false;
    }
    void aHostCommitsOfflineWithoutAReplicationPeer() {
        QFETCH(bool, pairingProof);
        qputenv("SOCIETY_TEST_ACCOUNT_DISCOVERY", "1");
        const auto restore = qScopeGuard([] { qunsetenv("SOCIETY_TEST_ACCOUNT_DISCOVERY"); });
        AccountServer authority; QVERIFY(authority.server.listen(QHostAddress::LocalHost));
        MemorySessionStore session;
        AccountController account(authority.url(), &session, nullptr);
        QSignalSpy restored(&account, &AccountController::pairingStateRestored);
        QVERIFY(account.login("builder@example.com", "FixtureOnly1!")); QTRY_VERIFY(account.signedIn());
        QTRY_COMPARE(restored.size(), 1);
        QTRY_VERIFY(!account.busy()); account.setAutomaticPairingEnabled(false);
        if (pairingProof) { account.requestPairingCredentials(); QTRY_VERIFY(!account.pairingCredentials().isEmpty()); }
        else authority.status = 503; // No fresh discovery proof is available offline.
        const auto scope = authority.scope();
        QTemporaryDir root(QString(SOCIETY_TEST_DIRECTORY) + "/offline-namespace-XXXXXX.societycontainer");
        const auto drive = iiSocietyContainer::SocietyDrive::create(root.path()); QVERIFY(drive);
        FakeDiscoveryService discovery; NetworkDriveController host(&discovery, QHostAddress::LocalHost);
        host.setContainerPath(root.path()); host.setAccountSession(&account);
        QTRY_COMPARE(host.namespaceState().value("role").toString(), QString("authority"));
        const auto head = host.namespaceState().value("head");
        authority.server.close(); // All subsequent work is device local.
        QFile file(root.filePath("Files/offline.txt")); QVERIFY(file.open(QIODevice::WriteOnly)); file.write("offline host truth"); file.close();
        QTRY_VERIFY(host.namespaceState().value("head") != head);
        const iiSocietyContainer::StorageMap committed(*drive);
        QTRY_COMPARE_WITH_TIMEOUT(committed.object("files/offline.txt").value("kind").toString(), QString("file"), 15000);
        QVERIFY(!host.connected()); QVERIFY(!host.synchronizationAvailable());
        QCOMPARE(host.namespaceState().value("namespace").toString(), drive->identifier());
        const auto state = host.namespaceState(); host.setRuntimeEnabled(false);
        iiSocietyHelper::Sync::Replica replica; QVERIFY(replica.open(root.path(), scope));
        QCOMPARE(replica.namespaceState().value("namespace").toString(), state.value("namespace").toString());
        QVERIFY(!replica.revision(state.value("head").toString()).isEmpty());
        QCOMPARE(replica.objectMetadata("files/offline.txt").value("kind"), "file");
        const auto persistedHead = replica.namespaceState().value("head");
        const auto persistedFile = replica.objectMetadata("files/offline.txt");
        replica.close(); QVERIFY(replica.open(root.path(), scope));
        QCOMPARE(replica.namespaceState().value("head"), persistedHead);
        QCOMPARE(replica.objectMetadata("files/offline.txt"), persistedFile);
    }
    void headlessNasHostsThroughTheAccountServer() {
        AccountServer authority; QVERIFY(authority.server.listen(QHostAddress::LocalHost));
        iiWebServer::SessionAuthenticator verifier(authority.url().resolved(QUrl("/Account/GraphQL")));
        iiWebServer::RelayServer relay([&](const auto &credential, auto done) { verifier.authenticate(credential, std::move(done)); });
        QVERIFY(relay.listen(iiWebServer::Address::loopback()));
        const QString endpoint = QString("ws://127.0.0.1:%1/society").arg(relay.port());
        QTemporaryDir root(QString(SOCIETY_TEST_DIRECTORY) + "/headless-server-XXXXXX");
        QVERIFY(QDir().mkpath(root.filePath("host.societycontainer"))); QVERIFY(QDir().mkpath(root.filePath("client.societycontainer")));
        const auto original = iiSocietyContainer::SocietyDrive::create(root.filePath("host.societycontainer"));
        QVERIFY(original); QVERIFY(iiSocietyContainer::SocietyDrive::create(root.filePath("client.societycontainer")));
        QFile model(root.filePath("host.societycontainer/Models/headless.bin")); QVERIFY(model.open(QIODevice::WriteOnly));
        model.write("NAS model bytes"); model.close();
        QFile credentials(root.filePath("login.json")); QVERIFY(credentials.open(QIODevice::WriteOnly));
        QVERIFY(credentials.setPermissions(QFile::ReadOwner | QFile::WriteOwner));
        credentials.write("{\"email\":\"builder@example.com\",\"password\":\"FixtureOnly1!\"}"); credentials.close();
        MemorySessionStore clientStore;
        AccountController account(authority.url(), &clientStore, nullptr);
        // The headless process uses this machine's identity, while the simulated
        // mobile client needs its own identity. Register the real host first.
        QVERIFY(registerFixtureContainer(authority, root.filePath("host.societycontainer"),
            account.manager()->deviceInfo().value("id").toString()));
        auto device = account.manager()->deviceInfo(); device["id"] = QString(64, '9');
        QVERIFY(account.manager()->setDeviceInfo(device));
        QProcess daemon;
        const auto cleanup = qScopeGuard([&] { daemon.terminate(); if (!daemon.waitForFinished(3000)) { daemon.kill(); daemon.waitForFinished(3000); } });
        daemon.start(QStringLiteral(SOCIETY_DAEMON_EXECUTABLE), {"--sync", "--server", endpoint,
            "--container", root.filePath("host.societycontainer"), "--directory", root.filePath("host.societycontainer/.society-runtime/helpers/v1"),
            "--account-url", authority.url().toString(), "--login-file", credentials.fileName(),
            "--status-file", root.filePath("host.societycontainer/.society-runtime/status.json")});
        QVERIFY(daemon.waitForStarted());
        const auto daemonState = [&] {
            QFile status(root.filePath("host.societycontainer/.society-runtime/status.json"));
            return status.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(status.readAll()).object() : QJsonObject{};
        };
        QTRY_VERIFY2_WITH_TIMEOUT(daemonState().value("hosting").toBool() && daemonState().value("connected").toBool(),
            qPrintable(QString::fromUtf8(QJsonDocument(daemonState()).toJson(QJsonDocument::Compact))), 25000);
        QVERIFY(account.login("builder@example.com", "FixtureOnly1!")); QTRY_VERIFY(account.signedIn() && !account.busy());
        MobileNetworkDevice client; client.setContainerPath(root.filePath("client.societycontainer")); client.setAccountSession(&account);
        QVERIFY(client.configureServer(QUrl(endpoint)));
        QTRY_VERIFY_WITH_TIMEOUT(iiSocietyHelper::Sync::Replica::binding(root.filePath("client.societycontainer")).value("complete").toBool(), 60000);
        QCOMPARE(iiSocietyContainer::SocietyDrive::open(root.filePath("client.societycontainer"))->identifier(), original->identifier());
        QVERIFY(!QFileInfo::exists(root.filePath("client.societycontainer/Models/headless.bin")));
        download(root.filePath("client.societycontainer"), "models/headless.bin");
        QFile mirrored(root.filePath("client.societycontainer/Models/headless.bin")); QVERIFY(mirrored.open(QIODevice::ReadOnly));
        QCOMPARE(mirrored.readAll(), QByteArray("NAS model bytes"));
        QFile status(root.filePath("host.societycontainer/.society-runtime/status.json")); QVERIFY(status.open(QIODevice::ReadOnly));
        const auto state = QJsonDocument::fromJson(status.readAll()).object();
        QVERIFY(state.value("hosting").toBool()); QVERIFY(state.value("serverConfigured").toBool());
        QCOMPARE(state.value("nearbyDevices").toInt(), 0); QVERIFY(!state.contains("credentials"));
        QVERIFY(!daemon.readAll().contains("FixtureOnly1!"));
    }
    void serverMustAuthenticateTheSameAccountBeforeItCanHost() {
        AccountServer authority; QVERIFY(authority.server.listen(QHostAddress::LocalHost));
        MemorySessionStore store; AccountController account(authority.url(), &store, nullptr);
        QVERIFY(account.login("builder@example.com", "FixtureOnly1!")); QTRY_VERIFY(account.signedIn());
        int attempts = 0;
        iiWebServer::RelayServer wrongAuthority([&](const auto &, auto done) {
            ++attempts; done({"another-account", QDateTime::currentDateTimeUtc().addSecs(60)});
        });
        QVERIFY(wrongAuthority.listen(iiWebServer::Address::loopback()));
        QTemporaryDir root(QString(SOCIETY_TEST_DIRECTORY) + "/server-wrong-account-XXXXXX.societycontainer");
        QVERIFY(iiSocietyContainer::SocietyDrive::create(root.path()));
        QVERIFY(registerFixtureContainer(authority, root.path(), account.manager()->deviceInfo().value("id").toString()));
        bool refreshed = false;
        QTRY_VERIFY(refreshed || (refreshed = account.manager()->refreshContainerDrive()));
        QTRY_COMPARE(account.manager()->account()->societyContainerDrive().value("containerId").toString(),
            iiSocietyContainer::SocietyDrive::open(root.path())->identifier());
        QTRY_VERIFY(!account.busy());
        NetworkDriveController network; network.setContainerPath(root.path()); network.setAccountSession(&account);
        QVERIFY(network.configureServer(QUrl(QString("ws://127.0.0.1:%1").arg(wrongAuthority.port()))));
        QTRY_VERIFY(attempts > 0);
        QTRY_VERIFY(network.status().contains("different account"));
        QVERIFY(!network.connected()); QVERIFY(!network.hosting()); QVERIFY(!network.synchronizationAvailable());
    }
    void selfHostedServerSynchronizesWithoutLanDiscovery() {
        AccountServer authority; QVERIFY(authority.server.listen(QHostAddress::LocalHost));
        MemorySessionStore hostStore, clientStore;
        AccountController hostAccount(authority.url(), &hostStore, nullptr), clientAccount(authority.url(), &clientStore, nullptr);
        auto device = hostAccount.manager()->deviceInfo(); device["id"] = QString(64, '1'); device["name"] = "NAS";
        QVERIFY(hostAccount.manager()->setDeviceInfo(device));
        device["id"] = QString(64, '2'); device["name"] = "Remote client";
        QVERIFY(clientAccount.manager()->setDeviceInfo(device));
        QVERIFY(hostAccount.login("builder@example.com", "FixtureOnly1!"));
        QVERIFY(clientAccount.login("builder@example.com", "FixtureOnly1!"));
        QTRY_VERIFY(hostAccount.signedIn() && clientAccount.signedIn());
        QVERIFY(hostAccount.pairingCredentials().isEmpty()); QVERIFY(clientAccount.pairingCredentials().isEmpty());
        iiWebServer::SessionAuthenticator verifier(authority.url().resolved(QUrl("/Account/GraphQL")));
        iiWebServer::RelayServer relay([&](const auto &credential, auto done) { verifier.authenticate(credential, std::move(done)); });
        QVERIFY(relay.listen(iiWebServer::Address::loopback()));
        const QUrl endpoint(QString("ws://127.0.0.1:%1/society").arg(relay.port()));
        QTemporaryDir hostRoot(QString(SOCIETY_TEST_DIRECTORY) + "/server-host-XXXXXX.societycontainer");
        QTemporaryDir clientRoot(QString(SOCIETY_TEST_DIRECTORY) + "/server-client-XXXXXX.societycontainer");
        const auto original = iiSocietyContainer::SocietyDrive::create(hostRoot.path());
        QVERIFY(original); QVERIFY(iiSocietyContainer::SocietyDrive::create(clientRoot.path()));
        QVERIFY(registerFixtureContainer(authority, hostRoot.path(), QString(64, '1')));
        bool hostRefreshed = false, clientRefreshed = false;
        QTRY_VERIFY(hostRefreshed || (hostRefreshed = hostAccount.manager()->refreshContainerDrive()));
        QTRY_VERIFY(clientRefreshed || (clientRefreshed = clientAccount.manager()->refreshContainerDrive()));
        QTRY_COMPARE(hostAccount.manager()->account()->societyContainerDrive().value("containerId").toString(), original->identifier());
        QTRY_COMPARE(clientAccount.manager()->account()->societyContainerDrive().value("containerId").toString(), original->identifier());
        QTRY_VERIFY(!hostAccount.busy() && !clientAccount.busy());
        const QByteArray contents(700000, 's');
        const auto write = [](const QString &path, const QByteArray &bytes) {
            QFile file(path); return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
        };
        const auto read = [](const QString &path) { QFile file(path); return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray(); };
        QVERIFY(write(hostRoot.filePath("Models/remote-model.bin"), contents));
        NetworkDriveController host(nullptr, QHostAddress::LocalHost); MobileNetworkDevice client(nullptr, QHostAddress::LocalHost);
        host.setContainerPath(hostRoot.path()); client.setContainerPath(clientRoot.path());
        host.setAccountSession(&hostAccount); client.setAccountSession(&clientAccount);
        QVERIFY(host.configureServer(endpoint)); QVERIFY(client.configureServer(endpoint));
        QVERIFY(!client.containerReady());
        QTRY_VERIFY(host.connected() && client.connected());
        QVERIFY(host.hosting()); QVERIFY(!client.hosting());
        QVERIFY(!host.discovering() && !client.discovering());
        // A connected transport can precede the namespace/host service. Wait
        // for the same readiness contract used by the client before an RPC.
        QTRY_VERIFY_WITH_TIMEOUT(iiSocietyHelper::Sync::Replica::binding(clientRoot.path()).value("complete").toBool(), 20000);
        QSignalSpy generationReplies(client.peer(), &iiWebServer::Peer::completed);
        const auto generationId = client.peer()->request(QString(64, '1'), {{"op", "society.generation"},
            {"schema", 1}, {"action", "status"}, {"id", "6d1f39f8-a22d-4e44-a846-d6823be23018"}});
        QTRY_VERIFY(std::any_of(generationReplies.cbegin(), generationReplies.cend(), [&](const auto &reply) {
            return reply[0].toString() == generationId;
        }));
        const auto generationReply = std::find_if(generationReplies.cbegin(), generationReplies.cend(), [&](const auto &reply) {
            return reply[0].toString() == generationId;
        });
        // An authenticated host reaches the SDK queue; an unknown job must not
        // turn into inference or a local model download.
        QCOMPARE((*generationReply)[1].toJsonObject().value("error").toString(), QString("generation_job_not_found"));
        const auto scope = iiSocietyHelper::Sync::Replica::binding(clientRoot.path()).value("scope").toString();
        QCOMPARE(iiSocietyHelper::Sync::Replica::primaryHost(hostRoot.path(), scope), hostAccount.manager()->deviceInfo().value("id").toString());
        QVERIFY(!QFileInfo::exists(clientRoot.filePath("Models/remote-model.bin")));
        download(clientRoot.path(), "models/remote-model.bin");
        QCOMPARE(read(clientRoot.filePath("Models/remote-model.bin")), contents);
        QCOMPARE(iiSocietyContainer::SocietyDrive::open(clientRoot.path())->identifier(), original->identifier());
        QVERIFY(write(clientRoot.filePath("Files/from-client.txt"), "client upload"));
        QTRY_COMPARE_WITH_TIMEOUT(read(hostRoot.filePath("Files/from-client.txt")), QByteArray("client upload"), 15000);
        // Host publication precedes the upload acknowledgement. Wait until the
        // client knows this is a clean cache before testing its invalidation.
        QTRY_VERIFY_WITH_TIMEOUT(iiSocietyContainer::StorageMap(
            *iiSocietyContainer::SocietyDrive::open(clientRoot.path()))
            .object("files/from-client.txt").contains("revision"), 15000);
        QVERIFY(write(hostRoot.filePath("Files/from-client.txt"), "host update"));
        QTRY_VERIFY_WITH_TIMEOUT(!QFileInfo::exists(clientRoot.filePath("Files/from-client.txt")), 15000);
        QTRY_COMPARE_WITH_TIMEOUT(iiSocietyContainer::StorageMap(
            *iiSocietyContainer::SocietyDrive::open(clientRoot.path()))
            .object("files/from-client.txt").value("hash").toString(),
            QString::fromLatin1(QCryptographicHash::hash("host update", QCryptographicHash::Sha256).toHex()), 15000);
        download(clientRoot.path(), "files/from-client.txt");
        QTRY_COMPARE_WITH_TIMEOUT(read(clientRoot.filePath("Files/from-client.txt")), QByteArray("host update"), 15000);
        QVERIFY(QFile::remove(clientRoot.filePath("Files/from-client.txt")));
        QTRY_VERIFY_WITH_TIMEOUT(!QFile::exists(hostRoot.filePath("Files/from-client.txt")), 15000);
        client.browse(hostAccount.manager()->deviceInfo().value("id").toString());
        QTRY_VERIFY(!client.busy()); QCOMPARE(client.transport(), QString("remote"));
        // Reconnect to the same server and resume queued changes without discovery.
        const auto port = relay.port(); relay.stop(); QTRY_VERIFY(!client.connected());
        QVERIFY(write(hostRoot.filePath("Files/offline.txt"), "reconnected"));
        QVERIFY(relay.listen(iiWebServer::Address::loopback(), port));
        QTRY_VERIFY_WITH_TIMEOUT(client.connected() && host.connected(), 10000);
        download(clientRoot.path(), "files/offline.txt");
        QTRY_COMPARE_WITH_TIMEOUT(read(clientRoot.filePath("Files/offline.txt")), QByteArray("reconnected"), 15000);
        QVERIFY(clientAccount.logout()); QTRY_VERIFY(!clientAccount.signedIn());
        QVERIFY(!client.connected()); QVERIFY(!client.synchronizationAvailable());
        QVERIFY(client.relayUrl().isEmpty());
    }
    void serverConfigurationRejectsUnsafeDestinationsAndKeepsTheSavedSession() {
        AccountServer authority; QVERIFY(authority.server.listen(QHostAddress::LocalHost));
        MemorySessionStore store;
        AccountController account(authority.url(), &store, nullptr);
        NetworkDriveController network; network.setAccountSession(&account);
        QSignalSpy restored(&account, &AccountController::pairingStateRestored);
        QVERIFY(account.login("builder@example.com", "FixtureOnly1!")); QTRY_VERIFY(account.signedIn());
        QTRY_COMPARE(restored.size(), 1);
        network.setRuntimeEnabled(false);
        const QUrl endpoint("wss://nas.example.test/society");
        QVERIFY(network.configureServer(endpoint));
        for (const auto &url : {"ws://nas.example.test/society", "http://nas.example.test", "wss://user:password@nas.example.test",
                "wss://nas.example.test/?token=secret", "wss://nas.example.test/#fragment", "wss://nas.example.test:0"}) {
            QVERIFY(!network.configureServer(QUrl(url)));
            QCOMPARE(network.relayUrl(), endpoint); QCOMPARE(network.mode(), NetworkDriveController::HostMode);
        }
        QVERIFY(!account.serverConfiguration().contains("host"));
        // A legacy desktop that saved Client mode must still reopen as a host.
        QVERIFY(account.setServerConfiguration({{"url", endpoint.toString()}, {"host", false}}));
        AccountController reopened(authority.url(), &store, nullptr);
        NetworkDriveController restoredNetwork; restoredNetwork.setRuntimeEnabled(false); restoredNetwork.setAccountSession(&reopened);
        QTRY_VERIFY(reopened.signedIn()); QTRY_COMPARE(restoredNetwork.relayUrl(), endpoint);
        QCOMPARE(restoredNetwork.mode(), NetworkDriveController::HostMode);
        QVERIFY(!reopened.serverConfiguration().contains("host"));
        QVERIFY(restoredNetwork.automaticPairingEnabled()); QVERIFY(!restoredNetwork.connected());
        QVERIFY(network.configureServer({})); QVERIFY(network.relayUrl().isEmpty());
    }
    void initTestCase() {
        const QString daemon = QStringLiteral(SOCIETY_DAEMON_EXECUTABLE);
        QVERIFY2(!daemon.isEmpty() && QFileInfo(daemon).isExecutable(), qPrintable(daemon));
        QNetworkProxy::setApplicationProxy(QNetworkProxy::NoProxy);
        qmlRegisterType<AccountController>("Society", 1, 0, "AccountController");
    }
    void loginSharesTheCompleteModelAndRevokesSession() {
        AccountServer server; QVERIFY(server.server.listen(QHostAddress::LocalHost)); QVERIFY(!server.profile.isEmpty());
        AccountController account(server.url());
        NetworkDriveController network; network.setAccountSession(&account);
        iiSocietyHelper::Helper helper; helper.setAccountManager(account.manager());
        QCOMPARE(network.accountManager(), helper.accountManager());
        QCOMPARE(account.manager()->deviceInfo().value("appId").toString(), QString("com.iisacc.society"));
        QVERIFY(account.login("builder@example.com", "FixtureOnly1!"));
        QTRY_VERIFY(account.signedIn()); QVERIFY(network.signedIn());
        QCOMPARE(helper.account()->toVariantMap(), server.profile.toVariantMap());
        QVERIFY(!network.connected()); // Account login does not require a relay address.
        QCOMPARE(server.sessionRequests()[0].value("device").toObject().value("appId").toString(), QString("com.iisacc.society"));
        QVERIFY(!account.codeRequired());
        QCOMPARE(server.sessionRequests().size(), 1);
        QCOMPARE(server.sessionRequests()[0].value("intent").toString(), QString("login"));
        QVERIFY(!account.relayCredential().isEmpty());
        QVERIFY(account.refresh()); QTRY_VERIFY(!account.busy());
        QVERIFY(account.signedIn());
        QVERIFY(server.sessionHeaders()[1].contains("iisacc_login_session=fixture-session"));
        QVERIFY(account.logout()); QTRY_VERIFY(!account.busy());
        QVERIFY(!account.signedIn()); QVERIFY(!network.signedIn());
        QVERIFY(!helper.account()->isPresent()); QVERIFY(account.relayCredential().isEmpty());
        QCOMPARE(server.sessionRequests().last().value("intent").toString(), QString("logout"));
        for (qsizetype i = 1; i < server.sessionRequests().size(); ++i) QVERIFY(!server.sessionRequests()[i].contains("password"));
    }
    void automaticPairingCredentialsUsePrivateSessionAndClearOnLogout() {
        AccountServer server; QVERIFY(server.server.listen(QHostAddress::LocalHost));
        AccountController account(server.url());
        account.requestPairingCredentials(); QVERIFY(server.sessionRequests().isEmpty());
        QVERIFY(account.login("builder@example.com", "FixtureOnly1!")); QTRY_VERIFY(account.signedIn());
        QSignalSpy proof(&account, &AccountController::pairingCredentialsChanged);
        account.requestPairingCredentials(); account.requestPairingCredentials();
        QTRY_COMPARE(proof.size(), 1); QVERIFY(!account.pairingCredentials().isEmpty());
        QCOMPARE(server.sessionRequests().size(), 2); QCOMPARE(server.sessionRequests()[1].value("intent"), "pairing");
        QVERIFY(server.sessionHeaders()[1].contains("iisacc_login_session=fixture-session"));
        QVERIFY(!server.sessionRequests()[1].contains("password"));
        account.requestPairingCredentials(); QTest::qWait(50); QCOMPARE(server.sessionRequests().size(), 2);
        QVERIFY(account.logout()); QVERIFY(account.pairingCredentials().isEmpty());
        QTRY_VERIFY(!account.signedIn());
    }
    void groupContainerRestoresLoginPairingAndPauseAcrossLaunches() {
        AccountServer server; QVERIFY(server.server.listen(QHostAddress::LocalHost));
        QTemporaryDir dir(QString(SOCIETY_TEST_DIRECTORY) + "/account-group-XXXXXX.societycontainer"); QVERIFY(dir.isValid());
        MemorySessionStore keys, legacy;
        QString pairingKey;
        {
            GroupSessionStore store(dir.path(), &keys, &legacy);
            AccountController account(server.url(), &store, nullptr);
            NetworkDriveController network; network.setAccountSession(&account);
            QSignalSpy loaded(&account, &AccountController::pairingStateRestored);
            QVERIFY(account.login("builder@example.com", "FixtureOnly1!")); QTRY_VERIFY(account.signedIn());
            QTRY_COMPARE(loaded.size(), 1);
            account.requestPairingCredentials(); QTRY_VERIFY(!account.pairingCredentials().isEmpty());
            QSignalSpy deviceChanges(&account, &AccountController::rememberedDevicesChanged);
            QSignalSpy accountChanges(&account, &AccountController::changed);
            account.rememberPairedDevice(QString(64, 'c'), "Fixture phone", "phone");
            QVERIFY(deviceChanges.size() > 0);
            QCOMPARE(accountChanges.size(), 0); // Remembering a paired device must not reenter account/discovery updates.
            QCOMPARE(account.property("rememberedDevices").toList().size(), 1);
            QCOMPARE(account.rememberedDevices().first().toMap().value("kind").toString(), QString("phone"));
            network.disconnectSession(); QVERIFY(!account.automaticPairingEnabled());
            pairingKey = "pairing-v1-" + QString::fromLatin1(QCryptographicHash::hash(server.url().toEncoded() + '\n'
                + account.manager()->deviceInfo().value("id").toString().toUtf8(), QCryptographicHash::Sha256).toHex());
            bool read = false;
            store.read(pairingKey, [&](auto result) {
                QCOMPARE(result.error, iisacc::accounts::SessionStore::Error::None);
                const auto state = QJsonDocument::fromJson(result.data).object();
                QVERIFY(!state.value("automaticEnabled").toBool()); QCOMPARE(state.value("peers").toArray().size(), 1);
                QVERIFY(!state.value("credentials").toObject().isEmpty());
                QCOMPARE(state.value("schemaVersion").toInt(), 3);
                QVERIFY(!state.contains("snapshot")); QVERIFY(!state.contains("nextAccountCheck"));
                QVERIFY(account.manager()->matchesSessionBinding(state.value("binding").toObject().toVariantMap())); read = true;
            });
            QTRY_VERIFY(read); QVERIFY(account.errorString().isEmpty());
        }
        const auto before = server.sessionRequests().size();
        {
            GroupSessionStore store(dir.path(), &keys, &legacy);
            AccountController account(server.url(), &store, nullptr);
            NetworkDriveController network; network.setAccountSession(&account);
            QSignalSpy loaded(&account, &AccountController::pairingStateRestored);
            QTRY_VERIFY(account.signedIn()); QTRY_COMPARE(loaded.size(), 1);
            QVERIFY(!account.pairingCredentials().isEmpty()); QCOMPARE(account.rememberedPeers().size(), 1);
            QCOMPARE(account.rememberedDevices().size(), 1);
            QVERIFY(!network.automaticPairingEnabled());
            account.requestPairingCredentials();
            QCOMPARE(server.sessionRequests().size(), before);
            QCOMPARE(account.pairingCredentials().value("version").toInt(), 2);
            QVERIFY(account.logout()); QTRY_VERIFY(!account.signedIn());
            QVERIFY(account.pairingCredentials().isEmpty()); QVERIFY(account.rememberedPeers().isEmpty());
            QVERIFY(account.rememberedDevices().isEmpty());
            bool removed = false;
            store.read(pairingKey, [&](auto result) { QCOMPARE(result.error, iisacc::accounts::SessionStore::Error::Missing); removed = true; });
            QTRY_VERIFY(removed);
        }
        const auto loggedOutRequests = server.sessionRequests().size();
        GroupSessionStore store(dir.path(), &keys, &legacy);
        AccountController loggedOut(server.url(), &store, nullptr);
        QSignalSpy restored(loggedOut.manager(), &iisacc::accounts::AccountManager::restoringSessionChanged);
        QTRY_VERIFY(restored.size() >= 2);
        QVERIFY(!loggedOut.signedIn()); QCOMPARE(server.sessionRequests().size(), loggedOutRequests);
    }
    void cachedAccountPairsLocallyWhileTheAccountServerIsUnavailable() {
        AccountServer server; QVERIFY(server.server.listen(QHostAddress::LocalHost));
        MemorySessionStore store;
        {
            AccountController account(server.url(), &store, nullptr);
            QSignalSpy restored(&account, &AccountController::pairingStateRestored);
            QVERIFY(account.login("builder@example.com", "FixtureOnly1!")); QTRY_VERIFY(account.signedIn());
            QTRY_COMPARE(restored.size(), 1);
            account.requestPairingCredentials(); QTRY_VERIFY(!account.pairingCredentials().isEmpty());
            QTRY_VERIFY(!store.values.isEmpty());
        }
        const auto before = server.sessionRequests().size(); server.status = 503;
        AccountController account(server.url(), &store, nullptr);
        QTRY_VERIFY(account.signedIn());
        QCOMPARE(server.sessionRequests().size(), before);
        QTRY_VERIFY(!account.pairingCredentials().isEmpty());
        FakeDiscoveryService a, b;
        NearbyDevices desktop(&a, QHostAddress::LocalHost), mobile(&b, QHostAddress::LocalHost);
        const auto credentials = account.pairingCredentials(); const auto scope = credentials.value("scope").toString();
        desktop.setIdentity(scope, "cached-desktop", "Cached desktop", "pc", true);
        mobile.setIdentity(scope, "cached-mobile", "Cached mobile", "phone", false);
        desktop.setCredentials(credentials); mobile.setCredentials(credentials);
        a.announceTo(b); b.announceTo(a);
        QVERIFY(desktop.devices()[0].toMap().value("verified").toBool());
        QVERIFY(mobile.devices()[0].toMap().value("verified").toBool());
        for (int tick = 0; tick < 100; ++tick) account.requestPairingCredentials();
        QTest::qWait(100); QCOMPARE(server.sessionRequests().size(), before);
        QVERIFY(account.refresh()); QTRY_VERIFY(!account.busy());
        QVERIFY(account.signedIn()); QVERIFY(!account.pairingCredentials().isEmpty());
        for (int tick = 0; tick < 100; ++tick) account.requestPairingCredentials();
        QTest::qWait(100); QCOMPARE(server.sessionRequests().size(), before + 1);
        server.status = 401; QVERIFY(account.refresh()); QTRY_VERIFY(!account.busy());
        QVERIFY(!account.signedIn()); QVERIFY(account.pairingCredentials().isEmpty());
        AccountController revoked(server.url(), &store, nullptr);
        QSignalSpy restored(revoked.manager(), &iisacc::accounts::AccountManager::restoringSessionChanged);
        QTRY_VERIFY(restored.size() >= 2); QVERIFY(!revoked.signedIn());
    }
    void freshLegacyCredentialsAttemptAnImmediateUpgrade_data() {
        QTest::addColumn<int>("serverVersion");
        QTest::newRow("current-server") << 2;
        QTest::newRow("legacy-server") << 1;
    }
    void freshLegacyCredentialsAttemptAnImmediateUpgrade() {
        QFETCH(int, serverVersion);
        AccountServer server; QVERIFY(server.server.listen(QHostAddress::LocalHost));
        server.pairingVersion = 1;
        MemorySessionStore store; QString pairingKey;
        {
            AccountController account(server.url(), &store, nullptr);
            QSignalSpy loaded(&account, &AccountController::pairingStateRestored);
            QVERIFY(account.login("builder@example.com", "FixtureOnly1!")); QTRY_VERIFY(account.signedIn());
            QTRY_COMPARE(loaded.size(), 1); account.requestPairingCredentials();
            QTRY_VERIFY(!account.pairingCredentials().isEmpty());
            for (const auto &key : store.values.keys()) if (key.startsWith("pairing-v1-")) pairingKey = key;
        }
        QVERIFY(!pairingKey.isEmpty());
        auto record = QJsonDocument::fromJson(store.values.value(pairingKey)).object();
        record.insert("schemaVersion", 1);
        const auto binding = record.take("binding").toObject();
        for (auto it = binding.begin(); it != binding.end(); ++it) record.insert(it.key(), it.value());
        record.remove("requestBlocked");
        for (const auto *field : {"snapshot", "accountVerifiedAt", "nextAccountCheck", "pairingRetryAt", "pairingFailures"}) record.remove(field);
        store.values[pairingKey] = QJsonDocument(record).toJson();
        server.pairingVersion = serverVersion; const auto before = server.sessionRequests().size();
        {
            AccountController account(server.url(), &store, nullptr);
            QSignalSpy loaded(&account, &AccountController::pairingStateRestored);
            QTRY_VERIFY(account.signedIn()); QTRY_COMPARE(loaded.size(), 1);
            QCOMPARE(account.pairingCredentials().value("version").toInt(1), 1);
            account.requestPairingCredentials();
            QTRY_COMPARE(server.sessionRequests().size(), before + 1);
            QTRY_COMPARE(QJsonDocument::fromJson(store.values.value(pairingKey)).object().value("schemaVersion").toInt(), 3);
            QTRY_COMPARE(account.pairingCredentials().value("version").toInt(1), serverVersion);
            for (int attempt = 0; attempt < 100; ++attempt) account.requestPairingCredentials();
            QTest::qWait(100); QCOMPARE(server.sessionRequests().size(), before + 1);
        }
        if (serverVersion == 2) {
            server.status = 503;
            AccountController cached(server.url(), &store, nullptr);
            QTRY_VERIFY(cached.signedIn()); QCOMPARE(server.sessionRequests().size(), before + 1);
        }
    }
    void failedSeedAcquisitionNeedsANewTriggerAcrossRestarts() {
        AccountServer server; QVERIFY(server.server.listen(QHostAddress::LocalHost));
        MemorySessionStore store; QString pairingKey;
        {
            AccountController account(server.url(), &store, nullptr);
            QSignalSpy loaded(&account, &AccountController::pairingStateRestored);
            QVERIFY(account.login("builder@example.com", "FixtureOnly1!")); QTRY_VERIFY(account.signedIn());
            QTRY_COMPARE(loaded.size(), 1); account.requestPairingCredentials();
            QTRY_VERIFY(!account.pairingCredentials().isEmpty());
            for (const auto &key : store.values.keys()) if (key.startsWith("pairing-v1-")) pairingKey = key;
        }
        QVERIFY(!pairingKey.isEmpty());
        auto record = QJsonDocument::fromJson(store.values.value(pairingKey)).object();
        auto proof = record.value("credentials").toObject();
        proof.insert("issuedAt", QDateTime::currentDateTimeUtc().addSecs(-60).toString(Qt::ISODate));
        proof.insert("refreshAt", QDateTime::currentDateTimeUtc().addSecs(-1).toString(Qt::ISODate));
        record.insert("credentials", proof); store.values[pairingKey] = QJsonDocument(record).toJson();
        // refreshAt is advisory: a valid offline grant does not cause traffic.
        {
            AccountController cached(server.url(), &store, nullptr);
            QTRY_VERIFY(!cached.pairingCredentials().isEmpty());
            const auto idle = server.sessionRequests().size();
            for (int attempt = 0; attempt < 100; ++attempt) cached.requestPairingCredentials();
            QTest::qWait(100); QCOMPARE(server.sessionRequests().size(), idle);
        }
        proof.insert("expiresAt", QDateTime::currentDateTimeUtc().addSecs(-1).toString(Qt::ISODate));
        record.insert("credentials", proof); store.values[pairingKey] = QJsonDocument(record).toJson();
        server.status = 503; const auto before = server.sessionRequests().size();
        {
            AccountController account(server.url(), &store, nullptr);
            QSignalSpy restored(&account, &AccountController::pairingStateRestored);
            QTRY_VERIFY(account.signedIn()); QTRY_COMPARE(restored.size(), 1);
            for (int attempt = 0; attempt < 100; ++attempt) account.requestPairingCredentials();
            QTRY_COMPARE(server.sessionRequests().size(), before + 1);
            QTRY_VERIFY(QJsonDocument::fromJson(store.values.value(pairingKey)).object().value("requestBlocked").toBool());
            QVERIFY(account.pairingCredentials().isEmpty());
        }
        AccountController reopened(server.url(), &store, nullptr);
        QSignalSpy restored(&reopened, &AccountController::pairingStateRestored);
        QTRY_VERIFY(reopened.signedIn()); QTRY_COMPARE(restored.size(), 1);
        for (int attempt = 0; attempt < 100; ++attempt) reopened.requestPairingCredentials();
        QTest::qWait(100); QCOMPARE(server.sessionRequests().size(), before + 1);
        server.status = 200;
        QVERIFY(reopened.refresh()); QTRY_VERIFY(!reopened.busy());
        reopened.requestPairingCredentials(); QTRY_VERIFY(!reopened.pairingCredentials().isEmpty());
        QCOMPARE(server.sessionRequests().size(), before + 3);
    }
    void restoredPairingRequiresCurrentAccountDeviceSessionAndExpiry_data() {
        QTest::addColumn<QString>("invalidField");
        for (const auto *field : {"expiresAt", "sessionId", "deviceId", "userId"}) QTest::newRow(field) << QString(field);
    }
    void restoredPairingRequiresCurrentAccountDeviceSessionAndExpiry() {
        QFETCH(QString, invalidField);
        AccountServer server; QVERIFY(server.server.listen(QHostAddress::LocalHost));
        MemorySessionStore store;
        AccountController account(server.url(), &store, nullptr);
        const auto device = account.manager()->deviceInfo().value("id").toString();
        const auto key = "pairing-v1-" + QString::fromLatin1(QCryptographicHash::hash(server.url().toEncoded() + '\n'
            + device.toUtf8(), QCryptographicHash::Sha256).toHex());
        auto proof = pairingCredentialsFixture(QString(64, 'b'));
        proof.insert("sessionId", QString(32, 'a')); proof.insert("deviceId", device);
        proof.insert("refreshAt", QDateTime::currentDateTimeUtc().addSecs(200).toString(Qt::ISODate));
        if (invalidField == "expiresAt") proof.insert(invalidField, QDateTime::currentDateTimeUtc().addSecs(-1).toString(Qt::ISODate));
        else if (invalidField != "userId") proof.insert(invalidField, "different-fixture");
        const QJsonObject record{{"schemaVersion", 1}, {"origin", server.url().toString()}, {"deviceId", device},
            {"subject", server.profile.value("sub")}, {"userId", invalidField == "userId" ? QJsonValue("other-account") : server.profile.value("userId")},
            {"credentials", proof}, {"automaticEnabled", true}};
        store.values[key] = QJsonDocument(record).toJson(QJsonDocument::Compact);
        QSignalSpy loaded(&account, &AccountController::pairingStateRestored);
        QVERIFY(account.login("builder@example.com", "FixtureOnly1!")); QTRY_VERIFY(account.signedIn()); QTRY_COMPARE(loaded.size(), 1);
        QVERIFY(account.pairingCredentials().isEmpty());
        account.requestPairingCredentials(); QTRY_VERIFY(!account.pairingCredentials().isEmpty());
        QCOMPARE(server.sessionRequests().size(), 2); QCOMPARE(server.sessionRequests().last().value("intent"), "pairing");
    }
    void signedInAccountAutomaticallyStartsAuthenticatedDiscovery() {
        qputenv("SOCIETY_TEST_ACCOUNT_DISCOVERY", "1");
        const auto restore = qScopeGuard([] { qunsetenv("SOCIETY_TEST_ACCOUNT_DISCOVERY"); });
        AccountServer server; QVERIFY(server.server.listen(QHostAddress::LocalHost));
        FakeDiscoveryService discovery;
        QTemporaryDir root(QString(SOCIETY_TEST_DIRECTORY) + "/account-discovery-XXXXXX.societycontainer");
        QVERIFY(iiSocietyContainer::SocietyDrive::create(root.path()));
        MemorySessionStore store; AccountController account(server.url(), &store, nullptr);
        QVERIFY(registerFixtureContainer(server, root.path(), account.manager()->deviceInfo().value("id").toString()));
        NetworkDriveController network(&discovery, QHostAddress::LocalHost); network.setContainerPath(root.path()); network.setAccountSession(&account);
        QVERIFY(account.login("builder@example.com", "FixtureOnly1!"));
        QTRY_VERIFY(network.discovery()->authenticated());
        QCOMPARE(server.sessionRequests().size(), 2); QVERIFY(discovery.record.contains("proof"));
        QCOMPARE(discovery.record.value("scope").toString(), server.scope());
        QTest::qWait(5300); // Cross the actual LAN discovery timer without HTTP.
        QCOMPARE(server.sessionRequests().size(), 2);
        server.profile.insert("displayName", "Changed through account service");
        QVERIFY(account.manager()->notifyAccountChanged("profile-event-2"));
        QVERIFY(!account.manager()->notifyAccountChanged("profile-event-2"));
        QTRY_COMPARE(account.displayName(), QString("Changed through account service"));
        QTest::qWait(100); QCOMPARE(server.sessionRequests().size(), 3);
        QVERIFY(network.discovery()->authenticated());
        QVERIFY(account.logout()); QTRY_VERIFY(!account.signedIn());
        QVERIFY(!network.discovery()->active()); QVERIFY(network.pairingQueue().isEmpty());
    }
    void accountVerifiedPairingAutomaticallySynchronizesContainers() {
        qputenv("SOCIETY_TEST_ACCOUNT_DISCOVERY", "1");
        const auto restore = qScopeGuard([] { qunsetenv("SOCIETY_TEST_ACCOUNT_DISCOVERY"); });
        AccountServer server; QVERIFY(server.server.listen(QHostAddress::LocalHost));
        QTemporaryDir a(QString(SOCIETY_TEST_DIRECTORY) + "/account-sync-a-XXXXXX.societycontainer"), b(QString(SOCIETY_TEST_DIRECTORY) + "/account-sync-b-XXXXXX.societycontainer");
        QVERIFY(iiSocietyContainer::SocietyDrive::create(a.path())); QVERIFY(iiSocietyContainer::SocietyDrive::create(b.path()));
        QFile original(a.filePath("Models/from-desktop.bin")); QVERIFY(original.open(QIODevice::WriteOnly)); original.write(QByteArray(700000, 's')); original.close();
        QFile fromClient(b.filePath("Files/client.txt")); QVERIFY(fromClient.open(QIODevice::WriteOnly)); fromClient.write("client bytes"); fromClient.close();
        server.profile.insert("societyContainerDrive", QJsonObject{{"hostDeviceId", QString(64, 'a')},
            {"containerId", iiSocietyContainer::SocietyDrive::open(a.path())->identifier()}, {"revision", "1d02e288-9704-4c5a-979e-f9b60d1799ca"}, {"imagePath", "/Volumes/Society.sparsebundle"}});
        AccountController first(server.url()), second(server.url());
        auto one = first.manager()->deviceInfo(), two = second.manager()->deviceInfo();
        one.insert("id", QString(64, 'a')); two.insert("id", QString(64, 'b'));
        QVERIFY(first.manager()->setDeviceInfo(one)); QVERIFY(second.manager()->setDeviceInfo(two));
        FakeDiscoveryService firstDiscovery, secondDiscovery;
        NetworkDriveController host(&firstDiscovery, QHostAddress::LocalHost); MobileNetworkDevice client(&secondDiscovery, QHostAddress::LocalHost);
        host.setContainerPath(a.path()); client.setContainerPath(b.path()); host.setAccountSession(&first); client.setAccountSession(&second);
        QTimer announce;
        connect(&announce, &QTimer::timeout, this, [&] { firstDiscovery.announceTo(secondDiscovery); secondDiscovery.announceTo(firstDiscovery); });
        announce.start(30);
        QVERIFY(first.login("builder@example.com", "FixtureOnly1!")); QVERIFY(second.login("builder@example.com", "FixtureOnly1!"));
        QSignalSpy synced(&client, &NetworkDriveController::containerSynchronized);
        QTRY_VERIFY_WITH_TIMEOUT(host.hosting() && client.localPeer()->connected(), 15000);
        QTRY_VERIFY2_WITH_TIMEOUT(synced.size() > 0, qPrintable(client.synchronizationStatus()), 30000);
        const QJsonObject generationStatus{{"op", "society.generation"}, {"schema", 1}, {"action", "status"},
            {"id", "71084591-ccad-4de5-a29c-0fc08200ce24"}};
        QSignalSpy generationReplies(client.localPeer(), &iiWebServer::LanPeer::completed);
        const auto generationId = client.localPeer()->request(one.value("id").toString(), generationStatus);
        QTRY_VERIFY(std::any_of(generationReplies.cbegin(), generationReplies.cend(), [&](const auto &reply) {
            return reply[0].toString() == generationId;
        }));
        const auto generationReply = std::find_if(generationReplies.cbegin(), generationReplies.cend(), [&](const auto &reply) {
            return reply[0].toString() == generationId;
        });
        QCOMPARE((*generationReply)[1].toJsonObject().value("error").toString(), QString("generation_job_not_found"));
        QVERIFY(!QFileInfo::exists(b.filePath("Models/from-desktop.bin")));
        download(b.path(), "models/from-desktop.bin");
        QFile downloaded(b.filePath("Models/from-desktop.bin")); QVERIFY(downloaded.open(QIODevice::ReadOnly)); QCOMPARE(downloaded.readAll(), QByteArray(700000, 's'));
        QCOMPARE(iiSocietyContainer::SocietyDrive::open(a.path())->identifier(), iiSocietyContainer::SocietyDrive::open(b.path())->identifier());
        QVERIFY(client.containerReady());
        QTRY_VERIFY(client.hostConnectionReady());
        QVERIFY(!QFileInfo::exists(a.filePath("Files/client.txt")));
        QVERIFY(!QFileInfo::exists(b.filePath("Files/client.txt")));
        const auto mirror = iiSocietyHelper::Sync::Replica::binding(b.path());
        QFile retained(b.filePath(mirror.value("recovery").toString() + "/Files/client.txt"));
        QVERIFY(retained.open(QIODevice::ReadOnly)); QCOMPARE(retained.readAll(), QByteArray("client bytes"));
        QVERIFY(fromClient.open(QIODevice::WriteOnly)); fromClient.write("client bytes"); fromClient.close();
        synced.clear(); client.synchronizeNow(); QTRY_VERIFY_WITH_TIMEOUT(synced.size() > 0, 30000);
        // An already-running metadata round can finish before the newly
        // written file is scanned. Verify publication, not that unrelated edge.
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(a.filePath("Files/client.txt")), 15000);
        QFile uploaded(a.filePath("Files/client.txt")); QVERIFY(uploaded.open(QIODevice::ReadOnly)); QCOMPARE(uploaded.readAll(), QByteArray("client bytes"));
        QCOMPARE(server.sessionRequests().size(), 4); // Two logins + two pairing grants; drive-location reads are independent.
        QVERIFY(host.synchronizationAvailable());
        client.disconnectSession();
        QVERIFY(client.containerReady()); // Keep the replica while the UI asks for a host connection.
        QVERIFY(!client.hostConnectionReady());
        QCOMPARE(iiSocietyHelper::Sync::Replica::primaryHost(a.path(), first.pairingCredentials().value("scope").toString()), one.value("id").toString());
        QTRY_VERIFY(host.localPeer()->pairedDeviceIds().isEmpty());
        QTRY_VERIFY(!host.synchronizationAvailable());
        QVERIFY(host.hosting()); // A listener alone grants no replication access.
        host.pauseAutomaticPairing();
        QVERIFY(client.joinLocalHost(host.localPeer()->createOffer()));
        QTRY_VERIFY_WITH_TIMEOUT(client.hostConnectionReady(), 30000);
        // A new authoritative account registration revokes an already paired
        // manual connection and the old cached mirror immediately.
        auto registered = server.profile.value("societyContainerDrive").toObject();
        registered.insert("hostDeviceId", QString(64, 'd'));
        registered.insert("revision", "2d02e288-9704-4c5a-979e-f9b60d1799ca");
        server.profile.insert("societyContainerDrive", registered);
        bool refreshed = false;
        QTRY_VERIFY(refreshed || (refreshed = second.manager()->refreshContainerDrive()));
        QTRY_VERIFY(!client.localPeer()->connected());
        QVERIFY(!client.containerReady()); QVERIFY(!client.hostConnectionReady());
        QVERIFY(!client.joinLocalHost(host.localPeer()->createOffer()));
        client.disconnectSession(); QVERIFY(!client.hostConnectionReady());
        QTRY_VERIFY(host.localPeer()->pairedDeviceIds().isEmpty());
        // Match the manual pairing flow: automatic discovery must not cancel
        // the single-use offer while the unauthenticated probe is connecting.
        host.pauseAutomaticPairing();
        iiWebServer::LanPeer unverified;
        QVERIFY(unverified.join(host.localPeer()->createOffer(), QString(64, 'c'), "Manual client"));
        QTRY_COMPARE(unverified.phase(), QString("error"));
        QVERIFY(!unverified.connected()); QVERIFY(host.localPeer()->pairedDeviceIds().isEmpty());
        unverified.stop();
        QVERIFY(first.logout()); QTRY_VERIFY(!first.signedIn()); QTRY_VERIFY(!host.synchronizationAvailable());
        QVERIFY(!host.hosting());
    }
    void snapshotIsNotAnAuthenticatedSessionAndReferencesCanExpire() {
        AccountServer server;
        NetworkDriveController network;
        iiSocietyHelper::Helper helper;
        {
            AccountController account;
            network.setAccountSession(&account); helper.setAccountManager(account.manager());
            QVERIFY(account.manager()->readAccount(server.profile.toVariantMap()));
            QVERIFY(account.manager()->account()->isPresent());
            QVERIFY(!account.signedIn()); QVERIFY(!network.signedIn());
            QVERIFY(account.relayCredential().isEmpty());
        }
        QVERIFY(!network.accountSession()); QVERIFY(!network.accountManager()); QVERIFY(!helper.accountManager());
    }
    void pairingRejectionUsesTheSdkSessionDecision() {
        qputenv("SOCIETY_TEST_ACCOUNT_DISCOVERY", "1");
        const auto restore = qScopeGuard([] { qunsetenv("SOCIETY_TEST_ACCOUNT_DISCOVERY"); });
        AccountServer server; QVERIFY(server.server.listen(QHostAddress::LocalHost));
        AccountController account(server.url());
        QVERIFY(account.login("builder@example.com", "FixtureOnly1!")); QTRY_VERIFY(account.signedIn());
        QTRY_VERIFY(!account.busy());
        server.pairingStatus = 401; // Reject only the pairing operation; container refresh may overlap.
        FakeDiscoveryService discovery;
        NetworkDriveController network(&discovery, QHostAddress::LocalHost);
        QSignalSpy ending(account.manager(), &iisacc::accounts::AccountManager::sessionEnding);
        network.setAccountSession(&account);
        QTRY_COMPARE(ending.size(), 1); QVERIFY(!account.manager()->isAuthenticated());
        QVERIFY(!account.signedIn()); QVERIFY(!network.discovery()->authenticated());
        QVERIFY(account.pairingCredentials().isEmpty()); QCOMPARE(server.sessionRequests().size(), 2);
    }
    void errorsCancellationAndRetry() {
        AccountServer server; QVERIFY(server.server.listen(QHostAddress::LocalHost));
        AccountController account(server.url());
        server.status = 401;
        QVERIFY(account.login("builder@example.com", "FixtureOnly1!"));
        QVERIFY(!account.login("builder@example.com", "FixtureOnly1!"));
        QTRY_VERIFY(!account.busy());
        QVERIFY(!account.signedIn()); QVERIFY(!account.errorString().isEmpty());
        QCOMPARE(account.manager()->error(), iisacc::accounts::AccountManager::Error::InvalidCredentials);
        QVERIFY(!account.codeRequired());
        account.cancelLogin(); QVERIFY(account.errorString().isEmpty());
        server.status = 200; server.hang = true;
        account.manager()->setTimeoutMs(80);
        QVERIFY(account.login("builder@example.com", "FixtureOnly1!"));
        QTRY_VERIFY(!account.busy()); QVERIFY(!account.errorString().isEmpty());
        account.manager()->setTimeoutMs(15000);
        server.hang = false;
        QVERIFY(account.login("builder@example.com", "FixtureOnly1!")); QTRY_VERIFY(account.signedIn());
        QVERIFY(!account.codeRequired());
    }
    void responsiveLoginPanel_data() {
        QTest::addColumn<QSize>("size");
        QTest::newRow("desktop") << QSize(1120, 720);
        QTest::newRow("phone") << QSize(390, 844);
        QTest::newRow("compact-landscape") << QSize(640, 360);
    }
    void responsiveLoginPanel() {
        QFETCH(QSize, size);
        AccountServer server; QVERIFY(server.server.listen(QHostAddress::LocalHost));
        AccountController account(server.url());
        QQmlEngine engine; engine.addImportPath(SOCIETY_LVRS_QML_IMPORT_PATH);
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors) warnings.append(error.toString());
        });
        QQuickWindow window; window.resize(size); window.show();
        QQmlComponent component(&engine, QUrl(SOCIETY_ACCOUNT_QML_FILE));
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        std::unique_ptr<QObject> panel(component.createWithInitialProperties({
            {"manager", QVariant::fromValue(account.manager())}, {"parent", QVariant::fromValue(window.contentItem())}}));
        QVERIFY2(panel, qPrintable(component.errorString()));
        account.manager()->showLogin();
        QTRY_VERIFY(panel->property("visible").toBool());
        QVERIFY(panel->property("width").toReal() <= size.width());
        QVERIFY(panel->property("height").toReal() <= size.height());
        auto item = [&](const char *name) { return panel->findChild<QQuickItem *>(name); };
        auto *email = item("accountEmail"), *password = item("accountPassword"), *signIn = item("accountSignIn");
        QVERIFY(email && password && signIn);
        QVERIFY(!signIn->isEnabled());
        email->setProperty("text", "builder@example.com"); password->setProperty("text", "FixtureOnly1!");
        QTRY_VERIFY(signIn->isEnabled());
        QVERIFY(QMetaObject::invokeMethod(signIn, "clicked"));
        QCOMPARE(password->property("text").toString(), QString());
        QTRY_VERIFY(account.signedIn());
        QVERIFY(!item("accountCode")); QVERIFY(!item("accountVerify"));
        QCOMPARE(server.sessionRequests().size(), 1);
        auto *profile = item("accountDisplayName"); QVERIFY(profile); QTRY_VERIFY(profile->isVisible());
        QCOMPARE(profile->property("text").toString(), account.displayName());
        const auto screenshot = qEnvironmentVariable("SOCIETY_ACCOUNT_SCREENSHOT");
        if (!screenshot.isEmpty() && size.width() == 390) { QTest::qWait(150); QVERIFY(window.grabWindow().save(screenshot)); }
        auto *signOut = item("accountSignOut"); QVERIFY(signOut);
        QVERIFY(QMetaObject::invokeMethod(signOut, "clicked")); QTRY_VERIFY(!account.signedIn() && !account.busy());
        password = item("accountPassword"); QVERIFY(password);
        password->setProperty("text", "temporary");
        QVERIFY(QMetaObject::invokeMethod(panel.get(), "close")); QTRY_VERIFY(!panel->property("visible").toBool());
        account.manager()->showLogin();
        QTRY_VERIFY(panel->property("visible").toBool());
        QTRY_VERIFY(item("accountPassword"));
        QTRY_COMPARE(item("accountPassword")->property("text").toString(), QString());
        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
    }
};

int main(int argc, char **argv) {
    lvrs::AppBootstrapOptions options; options.applicationName = "SocietyAccountTests";
    options.quickStyleName = "Basic"; options.bootstrapGraphicsBackend = false;
    options.configureRenderQualityDefaults = false; options.logBootstrapDiagnostics = false; options.logGraphicsBackend = false;
    if (!lvrs::preApplicationBootstrap(options).ok) return 1;
    QGuiApplication app(argc, argv); lvrs::postApplicationBootstrap(app, options);
    AccountTests tests; return QTest::qExec(&tests, argc, argv);
}
#include "tst_account.moc"
