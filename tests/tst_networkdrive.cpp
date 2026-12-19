#include "MobileNetworkDevice.h"
#include "AuthenticatedNetworkFixture.h"
#include "FakeDiscoveryService.h"
#include "Daemon/AccountDriveRegistration.h"
#include "Daemon/AccountRecordWatcher.h"
#include "Society/Network/PairingCredentials.h"
#include "Society/Network/NetworkDriveController.h"
#include "Society/Network/ClientReplication.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLockFile>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTcpServer>
#include <QTest>
#include <QMetaProperty>
#include <QElapsedTimer>
#include <QProcess>
#include <QProcessEnvironment>
#include <QUuid>

using namespace iiWebServer;
class NetworkDriveTests : public QObject {
    Q_OBJECT
private slots:
    // A direct view observer can choose another container while the older
    // selection is clearing its remote listing. The latest request owns the
    // selection even though the first call has not returned yet.
    void newerContainerSelectionWinsDuringRemoteReset() {
        QTemporaryDir root(QString(SOCIETY_TEST_DIRECTORY) + "/container-selection-XXXXXX");
        QVERIFY(root.isValid());
        const auto initial = root.filePath("initial.societycontainer");
        const auto older = root.filePath("older.societycontainer");
        const auto latest = root.filePath("latest.societycontainer");
        NetworkDriveController network(nullptr, QHostAddress::LocalHost);
        network.setRuntimeEnabled(false);
        network.setContainerPath(initial);
        bool requested = false;
        QObject observer;
        connect(&network, &NetworkDriveController::entriesChanged, &observer, [&] {
            if (requested) return;
            requested = true;
            network.setContainerPath(latest);
        });
        network.setContainerPath(older);
        QVERIFY(requested);
        QCOMPARE(network.containerPath(), latest);
    }

    // Choosing the still-current path is also a newer request: it cancels a
    // pending switch even when the public property has not changed yet.
    void choosingCurrentContainerCancelsAnInProgressSwitch() {
        QTemporaryDir root(QString(SOCIETY_TEST_DIRECTORY) + "/container-selection-cancel-XXXXXX");
        QVERIFY(root.isValid());
        const auto initial = root.filePath("initial.societycontainer");
        const auto older = root.filePath("older.societycontainer");
        NetworkDriveController network(nullptr, QHostAddress::LocalHost);
        network.setRuntimeEnabled(false);
        network.setContainerPath(initial);
        bool requested = false;
        QObject observer;
        connect(&network, &NetworkDriveController::entriesChanged, &observer, [&] {
            if (requested) return;
            requested = true;
            network.setContainerPath(initial);
        });
        network.setContainerPath(older);
        QVERIFY(requested);
        QCOMPARE(network.containerPath(), initial);
    }

    // Reaffirming the pending destination must not recursively restart the
    // same reset, even if a direct observer repeats that request every time.
    void repeatingPendingContainerDoesNotRestartSelection() {
        QTemporaryDir root(QString(SOCIETY_TEST_DIRECTORY) + "/container-repeat-XXXXXX");
        QVERIFY(root.isValid());
        const auto initial = root.filePath("initial.societycontainer");
        const auto selected = root.filePath("selected.societycontainer");
        NetworkDriveController network(nullptr, QHostAddress::LocalHost);
        network.setRuntimeEnabled(false);
        network.setContainerPath(initial);
        int resets = 0;
        QObject observer;
        connect(&network, &NetworkDriveController::entriesChanged, &observer, [&] {
            if (++resets < 5) network.setContainerPath(selected);
        });
        network.setContainerPath(selected);
        QCOMPARE(network.containerPath(), selected);
        QCOMPARE(resets, 1);
    }

    // A view may echo a just-published value back to its property setter.
    // This no-op must not suppress the remaining synchronization notification.
    void reaffirmingPublishedContainerKeepsFinalNotification() {
        QTemporaryDir root(QString(SOCIETY_TEST_DIRECTORY) + "/container-reaffirm-XXXXXX");
        QVERIFY(root.isValid());
        const auto selected = root.filePath("selected.societycontainer");
        NetworkDriveController network(nullptr, QHostAddress::LocalHost);
        network.setRuntimeEnabled(false);
        QSignalSpy synchronized(&network, &NetworkDriveController::synchronizationChanged);
        bool reaffirmed = false;
        QObject observer;
        connect(&network, &NetworkDriveController::configurationChanged, &observer, [&] {
            if (reaffirmed || network.containerPath() != selected) return;
            reaffirmed = true;
            synchronized.clear();
            network.setContainerPath(selected);
        });
        network.setContainerPath(selected);
        QVERIFY(reaffirmed);
        QVERIFY(!synchronized.isEmpty());
        QCOMPARE(network.containerPath(), selected);
    }

    // A client binding cannot report success or attach its account if a view
    // chose a different local package before the requested selection finished.
    void clientBindingRejectsSupersededContainer() {
        QTemporaryDir root(QString(SOCIETY_TEST_DIRECTORY) + "/client-binding-container-XXXXXX");
        QVERIFY(root.isValid());
        const auto initial = root.filePath("initial.societycontainer");
        const auto requested = root.filePath("requested.societycontainer");
        const auto latest = root.filePath("latest.societycontainer");
        AccountController account(QUrl("http://127.0.0.1:1"));
        MobileNetworkDevice network(nullptr, QHostAddress::LocalHost);
        network.setRuntimeEnabled(false);
        network.setContainerPath(initial);
        bool switched = false;
        QObject observer;
        connect(&network, &NetworkDriveController::entriesChanged, &observer, [&] {
            if (switched) return;
            switched = true;
            network.setContainerPath(latest);
        });
        QVERIFY(!bindClientReplication(network, account, requested));
        QVERIFY(switched);
        QCOMPARE(network.containerPath(), latest);
        QCOMPARE(network.accountSession(), nullptr);
    }

    // Likewise, a direct account observer can select a different account
    // while the requested account is being attached. Preserve that decision.
    void clientBindingRejectsReplacedAccount() {
        QTemporaryDir root(QString(SOCIETY_TEST_DIRECTORY) + "/client-binding-account-XXXXXX");
        QVERIFY(root.isValid());
        AccountController requested(QUrl("http://127.0.0.1:1"));
        AccountController replacement(QUrl("http://127.0.0.1:1"));
        MobileNetworkDevice network(nullptr, QHostAddress::LocalHost);
        network.setRuntimeEnabled(false);
        bool replaced = false;
        QObject observer;
        connect(&network, &NetworkDriveController::authChanged, &observer, [&] {
            if (replaced) return;
            replaced = true;
            network.setAccountSession(&replacement);
        });
        QVERIFY(!bindClientReplication(network, requested, root.filePath("selected.societycontainer")));
        QVERIFY(replaced);
        QCOMPARE(network.accountSession(), &replacement);
    }

    // Cancellation after the client has closed its replica must reopen the
    // still-selected package. Both peers and credentials are test-owned.
    void cancelledContainerSwitchRestoresMobileReplication() {
        const auto previous = qgetenv("SOCIETY_TEST_ACCOUNT_DISCOVERY");
        qputenv("SOCIETY_TEST_ACCOUNT_DISCOVERY", "1");
        const auto restore = qScopeGuard([&] {
            if (previous.isNull()) qunsetenv("SOCIETY_TEST_ACCOUNT_DISCOVERY");
            else qputenv("SOCIETY_TEST_ACCOUNT_DISCOVERY", previous);
        });
        QTemporaryDir root(QString(SOCIETY_TEST_DIRECTORY) + "/container-recovery-host-XXXXXX.societycontainer");
        QTemporaryDir local(QString(SOCIETY_TEST_DIRECTORY) + "/container-recovery-client-XXXXXX.societycontainer");
        QVERIFY(root.isValid() && local.isValid());
        QVERIFY(iiSocietyContainer::SocietyDrive::create(root.path()));
        QVERIFY(iiSocietyContainer::SocietyDrive::create(local.path()));
        QVERIFY(QDir(local.path()).mkpath(".society-sync"));
        AuthenticatedNetworkFixture identity; QVERIFY(identity.start(root.path(), true));
        identity.hostAccount->setAutomaticPairingEnabled(true);
        identity.clientAccount->setAutomaticPairingEnabled(true);
        FakeDiscoveryService hostDiscovery, mobileDiscovery;
        NetworkDriveController host(&hostDiscovery, QHostAddress::LocalHost);
        MobileNetworkDevice mobile(&mobileDiscovery, QHostAddress::LocalHost);
        host.setDesktopAccountReplicaEnabled(true);
        host.setContainerPath(root.path()); host.setAccountSession(identity.hostAccount.get());
        mobile.setContainerPath(local.path()); mobile.setAccountSession(identity.clientAccount.get());
        QTimer announce;
        connect(&announce, &QTimer::timeout, this, [&] {
            hostDiscovery.announceTo(mobileDiscovery); mobileDiscovery.announceTo(hostDiscovery);
        });
        announce.start(100);
        QSignalSpy completed(&mobile, &NetworkDriveController::containerSynchronized);
        QTRY_VERIFY_WITH_TIMEOUT(mobile.localPeer()->connected() && host.hosting(), 30000);
        QTRY_VERIFY_WITH_TIMEOUT(!completed.isEmpty(), 90000);
        const auto leasePath = local.filePath(".society-sync/client-session.lock");
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(leasePath), 10000);
        QLockFile contender(leasePath); contender.setStaleLockTime(0);
        QVERIFY(!contender.tryLock(0));

        bool armed = false, resetStarted = false, cancelled = false;
        bool sawNewPath = false, staleReadiness = false;
        QObject observers;
        connect(&mobile, &NetworkDriveController::entriesChanged, &observers, [&] {
            if (armed) resetStarted = true;
        });
        connect(&mobile, &NetworkDriveController::synchronizationChanged, &observers, [&] {
            if (!armed || !resetStarted || cancelled) return;
            cancelled = true;
            mobile.setContainerPath(local.path());
        });
        armed = true;
        mobile.setContainerPath(local.path() + QStringLiteral(".other"));
        armed = false;
        QVERIFY(cancelled);
        QCOMPARE(mobile.containerPath(), local.path());
        completed.clear(); mobile.synchronizeNow();
        QTRY_VERIFY_WITH_TIMEOUT(!completed.isEmpty(), 60000);
        QTRY_VERIFY_WITH_TIMEOUT(mobile.hostConnectionReady(), 30000);
        const auto other = local.path() + QStringLiteral(".other");
        connect(&mobile, &NetworkDriveController::synchronizationChanged, &observers, [&] {
            if (mobile.containerPath() != other) return;
            sawNewPath = true;
            staleReadiness = staleReadiness || mobile.containerReady();
        });
        mobile.setContainerPath(other);
        QVERIFY(sawNewPath);
        QVERIFY2(!staleReadiness, "The new path exposed the previous container's ready state");
        QVERIFY(!mobile.containerReady());
        announce.stop(); mobile.setRuntimeEnabled(false); host.setRuntimeEnabled(false);
    }

    void managedRelayCredentialsStayOnTheAccountOrigin() {
        AuthenticatedNetworkFixture identity; QVERIFY(identity.start());
        auto safe = identity.authority.url(); safe.setScheme("ws"); safe.setPath("/Account/SocietyRelay");
        QVERIFY(!identity.hostAccount->managedRelayCredential(safe).isEmpty());
        auto otherHost = safe; otherHost.setHost("127.0.0.2");
        QVERIFY(identity.hostAccount->managedRelayCredential(otherHost).isEmpty());
        auto otherPort = safe; otherPort.setPort(safe.port() + 1);
        QVERIFY(identity.hostAccount->managedRelayCredential(otherPort).isEmpty());
        auto query = safe; query.setQuery("credential=attacker");
        QVERIFY(identity.hostAccount->managedRelayCredential(query).isEmpty());
        auto plain = safe; plain.setScheme("http");
        QVERIFY(identity.hostAccount->managedRelayCredential(plain).isEmpty());
    }
    void managedRelayDiscoveryCannotChangeTheAccountOrigin() {
        const QUrl account("https://account.example.invalid:8443/Account/GraphQL");
        const auto valid = NetworkDriveController::managedRelayUrl(account, "/Account/SocietyRelay");
        QCOMPARE(valid.toString(), QString("wss://account.example.invalid:8443/Account/SocietyRelay"));
        const QUrl productAccount("https://iisacc.com/Account/GraphQL");
        QCOMPARE(NetworkDriveController::managedRelayUrl(productAccount, "wss://backend.iisacc.com/Account/SocietyRelay").toString(),
                 QString("wss://backend.iisacc.com/Account/SocietyRelay"));
        QVERIFY(NetworkDriveController::managedRelayUrl(productAccount, "wss://iisacc.com.attacker.invalid/Relay").isEmpty());
        for (const auto &path : {QString("//attacker.invalid/relay"), QString("/Account/../Relay"),
                                 QString("/Account/%2e%2e/Relay"), QString("/Account/Relay?secret=x"),
                                 QString("/Account/Relay#fragment"), QString("/Account\\Relay"),
                                 QString("wss://iisacc.com.attacker.invalid/Relay"), QString("wss://attacker.invalid/Relay")})
            QVERIFY(NetworkDriveController::managedRelayUrl(account, path).isEmpty());
        QVERIFY(NetworkDriveController::managedRelayUrl(QUrl("http://account.example.invalid"), "/Account/SocietyRelay").isEmpty());
    }
    // A signed LAN advertisement is only a connection opportunity, not
    // proof that the host can be reached. A stalled attempt must fall back.
    void verifiedLanAdvertisementFallsBackToRelayIfConnectionDoesNotComplete() {
        const auto previous = qgetenv("SOCIETY_TEST_ACCOUNT_DISCOVERY");
        qputenv("SOCIETY_TEST_ACCOUNT_DISCOVERY", "1");
        const auto restore = qScopeGuard([&] {
            if (previous.isNull()) qunsetenv("SOCIETY_TEST_ACCOUNT_DISCOVERY");
            else qputenv("SOCIETY_TEST_ACCOUNT_DISCOVERY", previous);
        });
        AuthenticatedNetworkFixture identity; QVERIFY(identity.start({}, true));
        QTemporaryDir local(QString(SOCIETY_TEST_DIRECTORY) + "/lan-relay-fallback-XXXXXX.societycontainer");
        QVERIFY(local.isValid()); QVERIFY(iiSocietyContainer::SocietyDrive::create(local.path()));
        FakeDiscoveryService hostDiscovery, clientDiscovery;
        NetworkDriveController host(&hostDiscovery, QHostAddress::LocalHost);
        MobileNetworkDevice client(&clientDiscovery, QHostAddress::LocalHost);
        host.setContainerPath(identity.container.path()); host.setAccountSession(identity.hostAccount.get());
        client.setContainerPath(local.path()); client.setAccountSession(identity.clientAccount.get());
        auto *delay = client.findChild<QTimer *>(QStringLiteral("NetworkDriveController.relayDiscoveryDelay"));
        QVERIFY(delay); delay->start(60000);
        QTRY_VERIFY(host.discovery()->authenticated() && client.discovery()->authenticated());
        hostDiscovery.announceTo(clientDiscovery);
        const auto primarySeen = [&] {
            for (const auto &value : client.nearbyDevices()) {
                const auto device = value.toMap();
                if (device.value("id").toString() == QString(64, 'a') && device.value("verified").toBool()) return true;
            }
            return false;
        };
        QTRY_VERIFY(primarySeen()); QVERIFY(!client.localPeer()->connected());
        const auto before = identity.authority.sessionRequests().size();
        identity.authority.relayPath = "/Account/SocietyRelay";
        QTest::qWait(150); QCOMPARE(identity.authority.sessionRequests().size(), before);
        QVERIFY(delay->isActive()); delay->start(1); // Exercise the actual fallback deadline without waiting.
        QTRY_COMPARE_WITH_TIMEOUT(identity.clientAccount->pairingCredentials().value("relayEndpoint").toString(),
                                  identity.authority.relayPath, 10000);
        client.setRuntimeEnabled(false); host.setRuntimeEnabled(false);
    }
    void verifiedAccountRefreshesAnOlderCachedProofForRelayDiscovery() {
        AuthenticatedNetworkFixture identity; QVERIFY(identity.start({}, true));
        QVERIFY(!identity.hostAccount->pairingCredentials().contains("relayEndpoint"));
        const auto before = identity.authority.sessionRequests().size();
        identity.authority.relayPath = "/Account/SocietyRelay";
        NetworkDriveController host(nullptr, QHostAddress::LocalHost);
        host.setDesktopAccountReplicaEnabled(true); host.setContainerPath(identity.container.path());
        host.setAccountSession(identity.hostAccount.get());
        QTRY_COMPARE_WITH_TIMEOUT(identity.hostAccount->pairingCredentials().value("relayEndpoint").toString(), QString("/Account/SocietyRelay"), 10000);
        QTRY_COMPARE_WITH_TIMEOUT(identity.authority.sessionRequests().size(), before + 1, 10000);
        identity.hostAccount->requestPairingCredentials(); QTest::qWait(100);
        QCOMPARE(identity.authority.sessionRequests().size(), before + 1);
        host.setRuntimeEnabled(false);
    }
    // Two product runtimes may borrow one account. Stopping either runtime
    // must release only its own discovery interest, including when the other
    // consumer uses the older account-level switch.
    void managedRelayDiscoverySurvivesAnotherControllerStopping() {
        AuthenticatedNetworkFixture identity;
        identity.authority.relayPath = "/Account/SocietyRelay";
        QVERIFY(identity.start({}, true));
        QCOMPARE(identity.hostAccount->pairingCredentials().value("relayEndpoint").toString(),
                 identity.authority.relayPath);
        auto *timer = identity.hostAccount->findChild<QTimer *>(QStringLiteral("AccountSession.managedRelayDiscovery"));
        QVERIFY(timer); QVERIFY(!timer->isActive());
        FakeDiscoveryService firstDiscovery, secondDiscovery, inactiveDiscovery;
        auto first = std::make_unique<NetworkDriveController>(&firstDiscovery, QHostAddress::LocalHost);
        auto second = std::make_unique<NetworkDriveController>(&secondDiscovery, QHostAddress::LocalHost);
        first->setDesktopAccountReplicaEnabled(true);
        second->setDesktopAccountReplicaEnabled(true);
        first->setAccountSession(identity.hostAccount.get());
        second->setAccountSession(identity.hostAccount.get());
        QTRY_VERIFY_WITH_TIMEOUT(timer->isActive(), 10000);

        first->setRuntimeEnabled(false);
        QVERIFY(timer->isActive());
        first->setRuntimeEnabled(true);
        QVERIFY(timer->isActive());
        first.reset();
        QVERIFY(timer->isActive());
        auto inactive = std::make_unique<NetworkDriveController>(&inactiveDiscovery, QHostAddress::LocalHost);
        inactive->setDesktopAccountReplicaEnabled(true);
        inactive->setRuntimeEnabled(false);
        inactive->setAccountSession(identity.hostAccount.get());
        inactive.reset();
        QVERIFY(timer->isActive());

        identity.hostAccount->setManagedRelayDiscoveryEnabled(true);
        second->setAccountSession(nullptr);
        QVERIFY(timer->isActive());
        identity.hostAccount->setManagedRelayDiscoveryEnabled(false);
        QVERIFY(!timer->isActive());
    }
    // A mobile replica may outlive the borrowed account; losing that account
    // must eventually release its on-disk lease for another local consumer.
    void destroyedAccountReleasesMobileReplicationLease() {
        AuthenticatedNetworkFixture identity; QVERIFY(identity.start({}, true));
        QTemporaryDir local(QString(SOCIETY_TEST_DIRECTORY) + "/retired-account-XXXXXX.societycontainer");
        QVERIFY(local.isValid()); QVERIFY(iiSocietyContainer::SocietyDrive::create(local.path()));
        QVERIFY(QDir(local.path()).mkpath(".society-sync"));
        QFile localEdit(local.filePath("Files/pending.txt"));
        QVERIFY(localEdit.open(QIODevice::WriteOnly)); QCOMPARE(localEdit.write("local edit"), qint64(10));
        localEdit.close();
        FakeDiscoveryService discovery;
        MobileNetworkDevice mobile(&discovery, QHostAddress::LocalHost);
        mobile.setContainerPath(local.path());
        mobile.setAccountSession(identity.clientAccount.get());
        const auto leasePath = local.filePath(".society-sync/client-session.lock");
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(leasePath), 10000);
        QLockFile contender(leasePath); contender.setStaleLockTime(0);
        QVERIFY(!contender.tryLock(0));
        mobile.pauseAutomaticPairing(false);
        QTest::qWait(150);
        identity.clientAccount.reset();
        QVERIFY(!mobile.signedIn());
        bool acquired = false;
        QTRY_VERIFY_WITH_TIMEOUT(acquired || (acquired = contender.tryLock(0)), 3000);
        contender.unlock();
        QVERIFY(localEdit.open(QIODevice::ReadOnly)); QCOMPARE(localEdit.readAll(), QByteArray("local edit"));
    }
    // A transport observer can attach a replacement account synchronously.
    // Cleanup for the retiring account must not release the new owner's lease.
    void replacementAccountDuringTransportStopRetainsItsLease() {
        AuthenticatedNetworkFixture identity; QVERIFY(identity.start({}, true));
        QTemporaryDir local(QString(SOCIETY_TEST_DIRECTORY) + "/replacement-account-XXXXXX.societycontainer");
        QVERIFY(local.isValid()); QVERIFY(iiSocietyContainer::SocietyDrive::create(local.path()));
        QVERIFY(QDir(local.path()).mkpath(".society-sync"));
        FakeDiscoveryService discovery;
        MobileNetworkDevice mobile(&discovery, QHostAddress::LocalHost);
        mobile.setContainerPath(local.path());
        mobile.setAccountSession(identity.clientAccount.get());
        const auto leasePath = local.filePath(".society-sync/client-session.lock");
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(leasePath), 10000);
        QLockFile contender(leasePath); contender.setStaleLockTime(0);
        QVERIFY(!contender.tryLock(0));
        mobile.pauseAutomaticPairing(false); QTest::qWait(150);
        bool replacing = false, replaced = false;
        connect(&mobile, &NetworkDriveController::transportStopped, &mobile, [&] {
            if (replacing || mobile.accountSession()) return;
            replacing = true;
            mobile.setAccountSession(identity.hostAccount.get());
            replaced = mobile.accountSession() == identity.hostAccount.get() && mobile.signedIn();
        });
        identity.clientAccount.reset();
        QVERIFY(replaced); QCOMPARE(mobile.accountSession(), identity.hostAccount.get());
        QVERIFY(!contender.tryLock(0));
        mobile.setRuntimeEnabled(false);
        QVERIFY(contender.tryLock(0)); contender.unlock();
    }
    // Replacing an account can synchronously trigger another replacement via
    // discovery teardown. Signals from the superseded account must never
    // detach the newer account or erase its discovery session afterwards.
    void replacementDuringDiscoveryTeardownKeepsTheLatestAccount() {
        const auto previous = qgetenv("SOCIETY_TEST_ACCOUNT_DISCOVERY");
        qputenv("SOCIETY_TEST_ACCOUNT_DISCOVERY", "1");
        const auto restore = qScopeGuard([&] {
            if (previous.isNull()) qunsetenv("SOCIETY_TEST_ACCOUNT_DISCOVERY");
            else qputenv("SOCIETY_TEST_ACCOUNT_DISCOVERY", previous);
        });
        AuthenticatedNetworkFixture identity; QVERIFY(identity.start({}, true));
        FakeDiscoveryService service;
        bool replace = false, replaced = false;
        NetworkDriveController network(&service, QHostAddress::LocalHost);
        network.setContainerPath(identity.container.path());
        network.setAccountSession(identity.hostAccount.get());
        QTRY_VERIFY(network.discovery()->authenticated());
        connect(network.discovery(), &NearbyDevices::identityEnding, &network, [&] {
            if (!replace) return;
            replace = false;
            network.setAccountSession(identity.hostAccount.get());
            replaced = network.accountSession() == identity.hostAccount.get();
        });
        replace = true;
        network.setAccountSession(identity.clientAccount.get());
        QVERIFY(replaced);
        QCOMPARE(network.accountSession(), identity.hostAccount.get());
        identity.clientAccount.reset();
        QCOMPARE(network.accountSession(), identity.hostAccount.get());
        QVERIFY(network.signedIn());
        QVERIFY(network.discovery()->authenticated());
        network.setRuntimeEnabled(false);
    }
    // A route start may synchronously notify an observer while retiring its
    // previous transport. The newer account or package owns subsequent work.
    void serverStartPreservesNewerAccountOrContainer_data() {
        QTest::addColumn<bool>("replaceAccount");
        QTest::newRow("account") << true;
        QTest::newRow("container") << false;
    }
    void serverStartPreservesNewerAccountOrContainer() {
        QFETCH(bool, replaceAccount);
        AuthenticatedNetworkFixture identity; QVERIFY(identity.start({}, true));
        QTemporaryDir other(QString(SOCIETY_TEST_DIRECTORY) + "/new-route-container-XXXXXX");
        QVERIFY(other.isValid());
        FakeDiscoveryService service;
        NetworkDriveController network(&service, QHostAddress::LocalHost);
        network.setRuntimeEnabled(false);
        network.setContainerPath(identity.container.path());
        network.setAccountSession(identity.hostAccount.get());
        bool armed = true, replaced = false;
        connect(&network, &NetworkDriveController::transportStopped, this, [&] {
            if (!armed) return;
            armed = false;
            if (replaceAccount) network.setAccountSession(identity.clientAccount.get());
            else network.setContainerPath(other.path());
            replaced = true;
        });
        PeerOptions options; options.relayUrl = QUrl("ws://127.0.0.1:1");
        options.credential = "fixture-only"; options.peerId = QString(64, 'a'); options.name = "Fixture";
        options.localEnabled = false;
        QVERIFY(!network.startSession(options));
        QVERIFY(replaced);
        QCOMPARE(network.accountSession(), replaceAccount ? identity.clientAccount.get() : identity.hostAccount.get());
        QCOMPARE(network.containerPath(), replaceAccount ? identity.container.path() : other.path());
        QVERIFY(network.activeRelayUrl() != options.relayUrl);
    }
    // A newer route may use the same account and container or select another
    // one. The older stop must not close the replacement relay peer.
    void newSessionDuringTransportStopRemainsConnected_data() {
        QTest::addColumn<bool>("switchContainer");
        QTest::newRow("same-container") << false;
        QTest::newRow("new-container") << true;
    }
    void newSessionDuringTransportStopRemainsConnected() {
        QFETCH(bool, switchContainer);
        AuthenticatedNetworkFixture identity; QVERIFY(identity.start({}, true));
        QTemporaryDir first(QString(SOCIETY_TEST_DIRECTORY) + "/route-before-XXXXXX.societycontainer");
        QTemporaryDir second(QString(SOCIETY_TEST_DIRECTORY) + "/route-after-XXXXXX.societycontainer");
        QVERIFY(first.isValid()); QVERIFY(second.isValid());
        QVERIFY(iiSocietyContainer::SocietyDrive::create(first.path()));
        QVERIFY(iiSocietyContainer::SocietyDrive::create(second.path()));
        RelayServer relay([&](const auto &, AuthCompletion done) {
            done({identity.principal(), QDateTime::currentDateTimeUtc().addSecs(60)});
        });
        QVERIFY(relay.listen(iiWebServer::Address::loopback()));
        FakeDiscoveryService service;
        MobileNetworkDevice network(&service, QHostAddress::LocalHost);
        network.setContainerPath(first.path()); network.setAccountSession(identity.clientAccount.get());
        PeerOptions replacement;
        replacement.relayUrl = QUrl(QString("ws://127.0.0.1:%1").arg(relay.port()));
        replacement.credential = "fixture-only"; replacement.peerId = QString(64, 'b');
        replacement.name = "Replacement"; replacement.localEnabled = false;
        auto old = replacement; old.peerId = QString(64, 'c'); old.name = "Retired";
        bool armed = true, newerStarted = false;
        connect(&network, &NetworkDriveController::transportStopped, this, [&] {
            if (!armed) return;
            armed = false;
            if (switchContainer) network.setContainerPath(second.path());
            newerStarted = network.startSession(replacement);
        });
        QVERIFY(!network.startSession(old)); QVERIFY(newerStarted);
        QCOMPARE(network.containerPath(), switchContainer ? second.path() : first.path());
        QTRY_VERIFY_WITH_TIMEOUT(network.peer()->isReady(), 10000);
        QCOMPARE(network.peer()->accountId(), identity.principal());
        network.setRuntimeEnabled(false);
    }
    // Disconnect is a newer explicit intent even when the selected identity
    // and container stay unchanged while an older start is being retired.
    void disconnectDuringTransportStopCancelsPendingStart() {
        AuthenticatedNetworkFixture identity; QVERIFY(identity.start({}, true));
        QTemporaryDir local(QString(SOCIETY_TEST_DIRECTORY) + "/route-cancel-XXXXXX.societycontainer");
        QVERIFY(local.isValid()); QVERIFY(iiSocietyContainer::SocietyDrive::create(local.path()));
        FakeDiscoveryService service;
        MobileNetworkDevice network(&service, QHostAddress::LocalHost);
        network.setContainerPath(local.path()); network.setAccountSession(identity.clientAccount.get());
        PeerOptions old; old.relayUrl = QUrl("ws://127.0.0.1:1");
        old.credential = "fixture-only"; old.peerId = QString(64, 'b'); old.name = "Retired"; old.localEnabled = false;
        bool armed = true, disconnected = false;
        connect(&network, &NetworkDriveController::transportStopped, this, [&] {
            if (!armed) return;
            armed = false; network.disconnectSession(); disconnected = true;
        });
        QVERIFY(!network.startSession(old)); QVERIFY(disconnected);
        QVERIFY(!network.peer()->isReady()); QVERIFY(network.activeRelayUrl() != old.relayUrl);
        network.setRuntimeEnabled(false);
    }
    // A managed relay and an automatic LAN host are independent routes. A
    // direct observer may start the LAN host before the relay start returns.
    void managedRelayStartAllowsConcurrentLocalHost() {
        const auto previous = qgetenv("SOCIETY_TEST_ACCOUNT_DISCOVERY");
        qputenv("SOCIETY_TEST_ACCOUNT_DISCOVERY", "1");
        const auto restore = qScopeGuard([&] {
            if (previous.isNull()) qunsetenv("SOCIETY_TEST_ACCOUNT_DISCOVERY");
            else qputenv("SOCIETY_TEST_ACCOUNT_DISCOVERY", previous);
        });
        AuthenticatedNetworkFixture identity;
        DeviceAuthenticator verify = [&](const QByteArray &cookie, DeviceAuthCompletion done) {
            const auto device = cookie.contains("iisacc_auth_id=fixture-" + QByteArray(64, 'a')) ? QString(64, 'a') : QString();
            done({{device.isEmpty() ? QString() : identity.principal(), QDateTime::currentDateTimeUtc().addSecs(60)}, device});
        };
        RelayServer relay(verify, RelayServer::DeviceBound); QVERIFY(relay.listen(iiWebServer::Address::loopback()));
        identity.authority.relayPath = "/Account/SocietyRelay";
        identity.authority.relayPort = relay.port(); identity.authority.distinctDeviceCookies = true;
        QVERIFY(identity.start({}, true)); identity.hostAccount->setAutomaticPairingEnabled(true);
        FakeDiscoveryService service;
        NetworkDriveController host(&service, QHostAddress::LocalHost);
        host.setDesktopAccountReplicaEnabled(true); host.setContainerPath(identity.container.path());
        bool armed = true, localStarted = false;
        connect(&host, &NetworkDriveController::entriesChanged, this, [&] {
            if (!armed || host.status() != QStringLiteral("Connecting to your devices…")) return;
            armed = false; localStarted = host.startLocalHost(true);
        });
        host.setAccountSession(identity.hostAccount.get());
        QTRY_VERIFY_WITH_TIMEOUT(!armed, 10000); QVERIFY(localStarted);
        QTRY_VERIFY_WITH_TIMEOUT(host.peer()->isReady() && host.localPeer()->hosting(), 10000);
        host.setRuntimeEnabled(false);
    }
    // The old route has already selected its options when entriesChanged is
    // emitted. A direct account replacement must prevent it starting a peer.
    void serverStartStopsWhenAccountChangesBeforePeerStart() {
        AuthenticatedNetworkFixture identity; QVERIFY(identity.start({}, true));
        QTemporaryDir local(QString(SOCIETY_TEST_DIRECTORY) + "/new-route-client-XXXXXX.societycontainer");
        QVERIFY(local.isValid()); QVERIFY(iiSocietyContainer::SocietyDrive::create(local.path()));
        FakeDiscoveryService service;
        MobileNetworkDevice network(&service, QHostAddress::LocalHost);
        network.setContainerPath(local.path());
        network.setAccountSession(identity.clientAccount.get());
        bool armed = true, replaced = false;
        connect(&network, &NetworkDriveController::entriesChanged, this, [&] {
            if (!armed || network.status() != QStringLiteral("Connecting to your devices…")) return;
            armed = false; network.setAccountSession(identity.hostAccount.get()); replaced = true;
        });
        PeerOptions options; options.relayUrl = QUrl("ws://127.0.0.1:1");
        options.credential = "fixture-only"; options.peerId = QString(64, 'b'); options.name = "Fixture";
        options.localEnabled = false;
        QVERIFY(!network.startSession(options));
        QVERIFY(replaced);
        QCOMPARE(network.accountSession(), identity.hostAccount.get());
        QVERIFY(network.activeRelayUrl() != options.relayUrl);
        network.setRuntimeEnabled(false);
    }
    // Pausing automatic pairing sends a direct notification. A replacement
    // account selected there must not inherit the old account's host start.
    void localHostStartStopsWhenAccountChangesDuringPause() {
        // The CTest environment disables restored-account discovery by default;
        // this case needs the fake discovery service to authenticate first.
        const auto previous = qgetenv("SOCIETY_TEST_ACCOUNT_DISCOVERY");
        qputenv("SOCIETY_TEST_ACCOUNT_DISCOVERY", "1");
        const auto restore = qScopeGuard([&] {
            if (previous.isNull()) qunsetenv("SOCIETY_TEST_ACCOUNT_DISCOVERY");
            else qputenv("SOCIETY_TEST_ACCOUNT_DISCOVERY", previous);
        });
        AuthenticatedNetworkFixture identity; QVERIFY(identity.start({}, true));
        identity.hostAccount->setAutomaticPairingEnabled(true);
        FakeDiscoveryService service;
        NetworkDriveController network(&service, QHostAddress::LocalHost);
        network.setContainerPath(identity.container.path());
        network.setAccountSession(identity.hostAccount.get());
        QTRY_VERIFY(network.discovery()->authenticated());
        QVERIFY(network.automaticPairingEnabled());
        QVERIFY(!network.localPeer()->hosting());
        bool armed = true, replaced = false;
        connect(&network, &NetworkDriveController::discoveryChanged, this, [&] {
            if (!armed) return;
            armed = false; network.setAccountSession(identity.clientAccount.get()); replaced = true;
        });
        QVERIFY(!network.startLocalHost(false));
        QVERIFY(replaced);
        QCOMPARE(network.accountSession(), identity.clientAccount.get());
        QVERIFY(!network.localPeer()->hosting());
        network.setRuntimeEnabled(false);
    }
    // A refresh started for the old account must not advertise its device as
    // the host after a synchronous observer has installed another account.
    void discoveryRefreshCannotAdvertiseTheRetiredAccountAsHost() {
        const auto previous = qgetenv("SOCIETY_TEST_ACCOUNT_DISCOVERY");
        qputenv("SOCIETY_TEST_ACCOUNT_DISCOVERY", "1");
        const auto restore = qScopeGuard([&] {
            if (previous.isNull()) qunsetenv("SOCIETY_TEST_ACCOUNT_DISCOVERY");
            else qputenv("SOCIETY_TEST_ACCOUNT_DISCOVERY", previous);
        });
        AuthenticatedNetworkFixture identity; QVERIFY(identity.start({}, true));
        identity.hostAccount->setAutomaticPairingEnabled(true);
        identity.clientAccount->setAutomaticPairingEnabled(true);
        FakeDiscoveryService service;
        bool replace = false, replaced = false;
        NetworkDriveController network(&service, QHostAddress::LocalHost);
        network.setContainerPath(identity.container.path());
        network.setAccountSession(identity.hostAccount.get());
        QTRY_VERIFY(network.discovery()->automaticHostAvailable());
        connect(network.discovery(), &NearbyDevices::identityEnding, &network, [&] {
            if (!replace) return;
            replace = false;
            network.setAccountSession(identity.clientAccount.get());
            replaced = network.accountSession() == identity.clientAccount.get();
        });
        auto device = identity.hostAccount->manager()->deviceInfo();
        device.insert("name", "Renamed fixture host");
        QVERIFY(identity.hostAccount->manager()->setDeviceInfo(device));
        replace = true;
        QVERIFY(QMetaObject::invokeMethod(identity.hostAccount.get(), "pairingCredentialsChanged", Qt::DirectConnection));
        QVERIFY(replaced);
        QCOMPARE(network.accountSession(), identity.clientAccount.get());
        QCOMPARE(network.discovery()->deviceId(), QString(64, 'b'));
        QVERIFY(network.discovery()->authenticated());
        QVERIFY(!network.discovery()->automaticHostAvailable());
        network.setRuntimeEnabled(false);
    }
    // Logout notifications for the retiring account can synchronously select
    // another account. The new account's saved server must remain selected.
    void replacementDuringSignOutKeepsTheNewAccountsServer() {
        AuthenticatedNetworkFixture identity; QVERIFY(identity.start({}, true));
        const QUrl replacementServer(QStringLiteral("ws://127.0.0.1:12345"));
        QVERIFY(identity.clientAccount->setServerConfiguration({{"url", replacementServer.toString()}}));
        FakeDiscoveryService service;
        bool replace = true, replaced = false;
        NetworkDriveController network(&service, QHostAddress::LocalHost);
        network.setContainerPath(identity.container.path());
        network.setAccountSession(identity.hostAccount.get());
        connect(&network, &NetworkDriveController::transportStopped, &network, [&] {
            if (!replace || network.signedIn()) return;
            replace = false;
            network.setAccountSession(identity.clientAccount.get());
            replaced = network.accountSession() == identity.clientAccount.get();
        });
        QTRY_VERIFY(!identity.hostAccount->busy());
        QVERIFY(identity.hostAccount->logout());
        QTRY_VERIFY_WITH_TIMEOUT(replaced, 10000);
        QCOMPARE(network.accountSession(), identity.clientAccount.get());
        QCOMPARE(network.relayUrl(), replacementServer);
        network.setRuntimeEnabled(false);
    }
    // A temporary account-service failure or a later relay deployment must
    // not strand a running device on an otherwise valid cached LAN proof.
    void managedRelayDiscoveryRetriesAndTracksAccountChanges() {
        AuthenticatedNetworkFixture identity; QVERIFY(identity.start({}, true));
        const auto original = identity.hostAccount->pairingCredentials();
        QVERIFY(!original.contains("relayEndpoint"));
        const auto pairingCount = [&] {
            return std::count_if(identity.authority.requests.cbegin(), identity.authority.requests.cend(),
                [](const auto &request) { return request.value("intent") == "pairing"; });
        };
        const auto before = pairingCount();
        identity.authority.pairingStatus = 503;
        identity.hostAccount->setManagedRelayDiscoveryEnabled(true);
        QTRY_COMPARE_WITH_TIMEOUT(pairingCount(), before + 1, 10000);
        auto *timer = identity.hostAccount->findChild<QTimer *>(QStringLiteral("AccountSession.managedRelayDiscovery"));
        QVERIFY(timer);
        QTRY_COMPARE_WITH_TIMEOUT(timer->interval(), 60000, 10000);
        QCOMPARE(identity.hostAccount->pairingCredentials(), original);
        QVERIFY(identity.hostAccount->signedIn());

        // Expedite the timer instead of making the test wait a minute. The
        // real timeout follows the same signal and account-session path.
        identity.authority.pairingStatus = 0;
        identity.authority.relayPath = "/Account/SocietyRelay";
        timer->start(1);
        QTRY_COMPARE_WITH_TIMEOUT(identity.hostAccount->pairingCredentials().value("relayEndpoint").toString(),
                                  QString("/Account/SocietyRelay"), 10000);
        QTRY_COMPARE_WITH_TIMEOUT(timer->interval(), 900000, 10000);
        identity.authority.relayPath = "/Account/ReplacementRelay";
        timer->start(1);
        QTRY_COMPARE_WITH_TIMEOUT(identity.hostAccount->pairingCredentials().value("relayEndpoint").toString(),
                                  QString("/Account/ReplacementRelay"), 10000);
        identity.authority.relayPath.clear();
        timer->start(1);
        QTRY_VERIFY_WITH_TIMEOUT(!identity.hostAccount->pairingCredentials().contains("relayEndpoint"), 10000);

        identity.hostAccount->setManagedRelayDiscoveryEnabled(false);
        QVERIFY(!timer->isActive());
        const auto disabled = pairingCount();
        timer->start(1); QTest::qWait(100);
        QCOMPARE(pairingCount(), disabled);

        // The owning network runtime controls the periodic work as well as
        // the transports; a paused or signed-out device must not poll.
        NetworkDriveController network(nullptr, QHostAddress::LocalHost);
        network.setDesktopAccountReplicaEnabled(true);
        network.setContainerPath(identity.container.path());
        network.setAccountSession(identity.hostAccount.get());
        QTRY_COMPARE_WITH_TIMEOUT(pairingCount(), disabled + 1, 10000);
        QTRY_COMPARE_WITH_TIMEOUT(timer->interval(), 900000, 10000);
        network.setRuntimeEnabled(false);
        QVERIFY(!timer->isActive());
        const auto paused = pairingCount();
        timer->start(1); QTest::qWait(100);
        QCOMPARE(pairingCount(), paused);
        network.setRuntimeEnabled(true);
        QTRY_VERIFY_WITH_TIMEOUT(timer->isActive(), 10000);
        // The server may receive a request already started before shutdown.
        // Let that response complete before checking for polling after logout;
        // the original no-new-requests assertion below remains unchanged.
        QTRY_COMPARE_WITH_TIMEOUT(pairingCount(), paused + 1, 10000);
        QTRY_COMPARE_WITH_TIMEOUT(timer->interval(), 900000, 10000);
        network.setRuntimeEnabled(false);
        QVERIFY(identity.hostAccount->logout());
        QTRY_VERIFY(!identity.hostAccount->signedIn());
        const auto signedOut = pairingCount();
        timer->start(1); QTest::qWait(100);
        QCOMPARE(pairingCount(), signedOut);
    }
    // The account registration callback receives explicit data from the
    // network owner; a changed selection may not be registered as its host.
    void firstHostRegistrationFollowsTheActiveOrRememberedContainer() {
        QTemporaryDir first(SOCIETY_TEST_DIRECTORY "/registered-owner-XXXXXX.societycontainer");
        QTemporaryDir next(SOCIETY_TEST_DIRECTORY "/registered-next-XXXXXX.societycontainer");
        const auto drive = iiSocietyContainer::SocietyDrive::create(first.path());
        QVERIFY(drive); QVERIFY(iiSocietyContainer::SocietyDrive::create(next.path()));
        const auto hosted = first.path();
        QString selected = next.path();
        const auto remembered = first.path();
        QVERIFY(accountHostRegistrationPath(hosted, selected, remembered).isEmpty());
        QVERIFY(accountHostRegistrationPath(hosted, {}, {}).isEmpty());
        QCOMPARE(accountHostRegistrationPath(hosted, {}, remembered), hosted);

        AccountServer authority; QVERIFY(authority.server.listen(QHostAddress::LocalHost));
        MemorySessionStore store;
        AccountController owner(authority.url(), &store, nullptr);
        auto device = owner.manager()->deviceInfo(); device["id"] = QString(64, 'a');
        QVERIFY(owner.manager()->setDeviceInfo(device));
        AccountDriveRegistration registration(owner.manager(), [&] {
            return accountHostRegistrationPath(hosted, selected, remembered);
        });
        QSignalSpy reads(owner.manager(), &iisacc::accounts::AccountManager::containerDriveSynchronized);
        QVERIFY(owner.login("builder@example.com", "FixtureOnly1!"));
        QTRY_VERIFY_WITH_TIMEOUT(!reads.isEmpty(), 10000);
        QVERIFY(authority.profile.value("societyContainerDrive").isNull());

        // When the current selection cannot be resolved, the same container
        // already owned by the network may be recovered from its stored path.
        selected.clear();
        bool refreshed = false;
        QTRY_VERIFY_WITH_TIMEOUT(refreshed || (refreshed = owner.manager()->refreshContainerDrive()), 10000);
        QTRY_COMPARE_WITH_TIMEOUT(authority.profile.value("societyContainerDrive").toObject().value("hostDeviceId").toString(),
                                  QString(64, 'a'), 10000);
        QCOMPARE(authority.profile.value("societyContainerDrive").toObject().value("containerId").toString(), drive->identifier());
        QCOMPARE(authority.profile.value("societyContainerDrive").toObject().value("imagePath").toString(), hosted);
    }
    void emptyHostSelectionDoesNotOpenTheDefaultContainer() {
        // Construct a separate valid package without opening it. Its orphan
        // is removed only if an SDK open starts the maintenance worker.
        QTemporaryDir unrelated(SOCIETY_TEST_DIRECTORY "/unselected-default-XXXXXX.societycontainer");
        QVERIFY(unrelated.isValid());
        const auto identifier = QUuid::createUuid().toString(QUuid::WithoutBraces);
        QJsonArray sections;
        for (const auto section : iiSocietyContainer::allStoreSections()) {
            const auto name = iiSocietyContainer::storeSectionName(section);
            QVERIFY(QDir(unrelated.path()).mkdir(name));
            sections.append(QJsonObject{{"id", iiSocietyContainer::storeSectionKey(section)}, {"name", name}, {"path", name}});
        }
        QFile manifest(unrelated.filePath(".society-drive.json")); QVERIFY(manifest.open(QIODevice::WriteOnly));
        const auto bytes = QJsonDocument(QJsonObject{{"type", "SocietyDrive"}, {"schemaVersion", 1},
            {"filesLayoutVersion", 1}, {"identifier", identifier}, {"displayName", "Society"}, {"sections", sections}}).toJson();
        QCOMPARE(manifest.write(bytes), qint64(bytes.size())); manifest.close();
        const auto orphanPath = unrelated.filePath(".society-write-unselected-test");
        QFile orphan(orphanPath); QVERIFY(orphan.open(QIODevice::WriteOnly)); QVERIFY(orphan.write("fixture") > 0); orphan.close();

        const bool hadDefault = qEnvironmentVariableIsSet("SOCIETY_CONTAINER_PATH");
        const auto previousDefault = qgetenv("SOCIETY_CONTAINER_PATH");
        qputenv("SOCIETY_CONTAINER_PATH", unrelated.path().toUtf8());
        const auto restoreDefault = qScopeGuard([&] {
            if (hadDefault) qputenv("SOCIETY_CONTAINER_PATH", previousDefault); else qunsetenv("SOCIETY_CONTAINER_PATH");
        });
        AccountServer authority; QVERIFY(authority.server.listen(QHostAddress::LocalHost));
        MemorySessionStore store;
        AccountController owner(authority.url(), &store, nullptr);
        auto device = owner.manager()->deviceInfo(); device["id"] = QString(64, 'a');
        QVERIFY(owner.manager()->setDeviceInfo(device));
        AccountDriveRegistration registration(owner.manager(), [] { return QString{}; });
        QSignalSpy reads(owner.manager(), &iisacc::accounts::AccountManager::containerDriveSynchronized);
        QVERIFY(owner.login("builder@example.com", "FixtureOnly1!"));
        QTRY_VERIFY_WITH_TIMEOUT(!reads.isEmpty(), 10000);
        QTest::qWait(3000);
        QVERIFY2(QFileInfo::exists(orphanPath), "An empty selection opened the unrelated default container");
        QVERIFY(authority.profile.value("societyContainerDrive").isNull());

        // Positive control: opening this exact fixture must trigger removal,
        // so the preceding assertion detects the unwanted SDK side effect.
        QVERIFY(iiSocietyContainer::SharedStorage::open(unrelated.path(), nullptr, true));
        QTRY_VERIFY_WITH_TIMEOUT(!QFileInfo::exists(orphanPath), 10000);
    }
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
            QVERIFY(scheduleAccountRecordReload(&scope, &watcher, [&] { return &watcher; }, recreate));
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
                const auto name = sends == 3 ? QStringLiteral("second") : QStringLiteral("first");
                QJsonObject result{{"ok", true}, {"container", sends == 4 ? QUuid::createUuid().toString(QUuid::WithoutBraces) : container},
                    {"version", "directory-v1"}, {"nextCursor", sends == 2 ? "first" : ""},
                    {"entries", QJsonArray{QJsonObject{{"path", QStringLiteral("models/") + name}, {"name", name}, {"kind", "file"}, {"size", "1"}}}}};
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

    // A response from an authenticated host still has to describe the file
    // that was requested; neither metadata nor a data chunk may be substituted
    // with a response for another logical path in the same container.
    void remoteContainerFileResponsesMatchTheRequestedPath() {
        const auto container = QUuid::createUuid().toString(QUuid::WithoutBraces);
        const QString requested = QStringLiteral("models/requested.bin");
        RemoteContainerAccess *access = nullptr;
        QJsonValue responsePath;
        int sends = 0;
        RemoteContainerAccess router([&](const QString &, const QJsonObject &envelope) {
            const auto id = QString::number(++sends);
            const auto message = envelope.value("message").toObject();
            QJsonObject result{{"ok", true}, {"container", container}, {"kind", "file"},
                               {"size", "3"}, {"version", "file-v1"}};
            if (!responsePath.isUndefined()) result.insert("path", responsePath);
            if (message.value("action") == "drive.read") {
                result.insert("offset", "0"); result.insert("data", "YWJj"); result.insert("eof", true);
            }
            const QJsonObject response{{"ok", true}, {"result", result}};
            QTimer::singleShot(0, this, [&, id, response] { access->receive(id, response, "local"); });
            return id;
        });
        access = &router;
        QSignalSpy replies(&router, &RemoteContainerAccess::completed);
        for (const auto &operation : {QStringLiteral("stat"), QStringLiteral("read")}) {
            const QList<QJsonValue> paths{QJsonValue(requested), QJsonValue(QStringLiteral("models/other.bin")),
                                          QJsonValue(7), QJsonValue(QJsonValue::Undefined)};
            for (const auto &path : paths) {
                responsePath = path;
                const auto count = replies.size();
                QVERIFY(!router.request("host", {{"op", operation}, {"path", requested}}, "account-scope", container).isEmpty());
                QTRY_COMPARE(replies.size(), count + 1);
                const auto result = replies.last()[1].toJsonObject();
                if (path.isString() && path.toString() == requested) QVERIFY(result.value("ok").toBool());
                else {
                    QVERIFY(!result.value("ok").toBool());
                    QCOMPARE(result.value("error").toString(), QStringLiteral("invalid_host_path"));
                }
            }
        }
    }

    // The product daemon enables the account replica policy for both desktop
    // roles. A client joins without an address or separate pairing credential,
    // and independent existing files and name collisions survive on both sides.
    void desktopAccountReplicaSynchronizesBothExistingContainers() {
        const auto previous = qgetenv("SOCIETY_TEST_ACCOUNT_DISCOVERY");
        qputenv("SOCIETY_TEST_ACCOUNT_DISCOVERY", "1");
        const auto restore = qScopeGuard([&] { if (previous.isNull()) qunsetenv("SOCIETY_TEST_ACCOUNT_DISCOVERY"); else qputenv("SOCIETY_TEST_ACCOUNT_DISCOVERY", previous); });
        QTemporaryDir root(SOCIETY_TEST_DIRECTORY "/replica-host-XXXXXX.societycontainer");
        QTemporaryDir local(SOCIETY_TEST_DIRECTORY "/replica-client-XXXXXX.societycontainer");
        const auto primary = iiSocietyContainer::SocietyDrive::create(root.path()); QVERIFY(primary);
        const auto own = iiSocietyContainer::SocietyDrive::create(local.path()); QVERIFY(own);
        const auto put = [](const QString &path, const QByteArray &bytes) {
            QFile file(path); return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
        };
        const auto read = [](const QString &path) {
            QFile file(path); return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
        };
        QVERIFY(put(root.filePath("Models/host.bin"), "host content"));
        QVERIFY(put(local.filePath("Files/client.txt"), "client content"));
        QVERIFY(put(root.filePath("Files/collision.txt"), "host collision"));
        QVERIFY(put(local.filePath("Files/collision.txt"), "client collision"));
        AuthenticatedNetworkFixture identity; QVERIFY(identity.start(root.path(), true));
        identity.hostAccount->setAutomaticPairingEnabled(true);
        identity.clientAccount->setAutomaticPairingEnabled(true);
        FakeDiscoveryService hostDiscovery, clientDiscovery;
        NetworkDriveController host(&hostDiscovery, QHostAddress::LocalHost), client(&clientDiscovery, QHostAddress::LocalHost);
        host.setDesktopAccountReplicaEnabled(true); client.setDesktopAccountReplicaEnabled(true);
        host.setContainerPath(root.path()); client.setContainerPath(local.path());
        host.setAccountSession(identity.hostAccount.get()); client.setAccountSession(identity.clientAccount.get());
        QTimer announce;
        connect(&announce, &QTimer::timeout, this, [&] { hostDiscovery.announceTo(clientDiscovery); clientDiscovery.announceTo(hostDiscovery); });
        announce.start(100);
        QTRY_VERIFY_WITH_TIMEOUT(client.localPeer()->connected() && host.hosting(), 30000);
        QTRY_VERIFY_WITH_TIMEOUT(read(root.filePath("Files/client.txt")) == QByteArray("client content"), 60000);
        QTRY_VERIFY_WITH_TIMEOUT(read(local.filePath("Models/host.bin")) == QByteArray("host content"), 60000);
        const auto adoptedPrimary = [&] {
            const auto drive = iiSocietyContainer::SocietyDrive::open(local.path());
            return drive && drive->identifier() == primary->identifier();
        };
        QTRY_VERIFY_WITH_TIMEOUT(adoptedPrimary(), 30000);
        QTRY_VERIFY_WITH_TIMEOUT(!QDir(root.filePath("Files")).entryList({"collision.txt.sync-conflict-*"}, QDir::Files).isEmpty(), 60000);
        const auto copies = QDir(root.filePath("Files")).entryList({"collision.txt.sync-conflict-*"}, QDir::Files);
        QCOMPARE(copies.size(), 1);
        QTRY_COMPARE_WITH_TIMEOUT(read(local.filePath("Files/" + copies.first())), read(root.filePath("Files/" + copies.first())), 30000);
        const QSet<QByteArray> values{read(root.filePath("Files/collision.txt")), read(root.filePath("Files/" + copies.first()))};
        QCOMPARE(values, (QSet<QByteArray>{"host collision", "client collision"}));
        QVERIFY(identity.clientAccount->logout()); QTRY_VERIFY(!client.localPeer()->connected());
        QCOMPARE(read(local.filePath("Files/client.txt")), QByteArray("client content"));
        announce.stop(); host.setRuntimeEnabled(false); client.setRuntimeEnabled(false);
    }

    // The external fixture supplies an isolated loopback account authority and
    // device-bound relay. Only login is synthetic; registration, account proof,
    // relay authentication and replication use their normal implementations.
    void accountServiceRelaySynchronizesThreeDesktops() {
        const auto origin = QUrl(qEnvironmentVariable("SOCIETY_TEST_ACCOUNT_STACK_ORIGIN"));
        if (origin.isEmpty()) QSKIP("The isolated account-service stack fixture is not enabled");
        QVERIFY(origin.scheme() == "http" && QHostAddress(origin.host()).isLoopback()
                && origin.port() > 0 && origin.path().isEmpty());
        const auto previous = qgetenv("SOCIETY_TEST_ACCOUNT_DISCOVERY");
        qputenv("SOCIETY_TEST_ACCOUNT_DISCOVERY", "1");
        const auto restore = qScopeGuard([&] {
            if (previous.isNull()) qunsetenv("SOCIETY_TEST_ACCOUNT_DISCOVERY");
            else qputenv("SOCIETY_TEST_ACCOUNT_DISCOVERY", previous);
        });
        QTemporaryDir root(SOCIETY_TEST_DIRECTORY "/account-stack-host-XXXXXX.societycontainer");
        QTemporaryDir first(SOCIETY_TEST_DIRECTORY "/account-stack-first-XXXXXX.societycontainer");
        QTemporaryDir second(SOCIETY_TEST_DIRECTORY "/account-stack-second-XXXXXX.societycontainer");
        for (const auto &directory : {root.path(), first.path(), second.path()}) {
            QVERIFY(!directory.isEmpty());
            QVERIFY(iiSocietyContainer::SocietyDrive::create(directory));
        }
        const auto put = [](const QString &path, const QByteArray &bytes) {
            QFile file(path); return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
        };
        const auto read = [](const QString &path) {
            QFile file(path); return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
        };
        QVERIFY(put(root.filePath("Files/host.txt"), "host"));
        QVERIFY(put(first.filePath("Files/first.txt"), "first"));
        QVERIFY(put(second.filePath("Files/second.txt"), "second"));

        MemorySessionStore hostStore, firstStore, secondStore;
        AccountController hostAccount(origin, &hostStore, nullptr);
        AccountController firstAccount(origin, &firstStore, nullptr);
        AccountController secondAccount(origin, &secondStore, nullptr);
        const QList<QPair<AccountController *, char>> accounts{
            {&hostAccount, 'a'}, {&firstAccount, 'b'}, {&secondAccount, 'd'}};
        for (const auto &[account, id] : accounts) {
            auto device = account->manager()->deviceInfo();
            device["id"] = QString(64, QLatin1Char(id));
            QVERIFY(account->manager()->setDeviceInfo(device));
        }
        AccountDriveRegistration registration(hostAccount.manager(), [&] { return root.path(); });
        QVERIFY(hostAccount.login("society-stack-owner@example.invalid", "FixtureOnly1!"));
        QTRY_VERIFY_WITH_TIMEOUT(hostAccount.signedIn() && !hostAccount.busy(), 15000);
        QTRY_COMPARE_WITH_TIMEOUT(hostAccount.manager()->account()->societyContainerDrive().value("hostDeviceId").toString(),
                                  QString(64, 'a'), 30000);
        const auto drive = iiSocietyContainer::SocietyDrive::open(root.path());
        QVERIFY(drive);
        QCOMPARE(hostAccount.manager()->account()->societyContainerDrive().value("containerId").toString(), drive->identifier());
        for (auto *account : {&firstAccount, &secondAccount}) {
            QVERIFY(account->login("society-stack-owner@example.invalid", "FixtureOnly1!"));
            QTRY_VERIFY_WITH_TIMEOUT(account->signedIn() && !account->busy(), 15000);
            QTRY_COMPARE_WITH_TIMEOUT(account->manager()->account()->societyContainerDrive().value("hostDeviceId").toString(),
                                      QString(64, 'a'), 30000);
        }
        FakeDiscoveryService hostDiscovery, firstDiscovery, secondDiscovery;
        NetworkDriveController host(&hostDiscovery, QHostAddress::LocalHost);
        NetworkDriveController one(&firstDiscovery, QHostAddress::LocalHost);
        NetworkDriveController two(&secondDiscovery, QHostAddress::LocalHost);
        for (auto *network : {&host, &one, &two}) network->setDesktopAccountReplicaEnabled(true);
        host.setContainerPath(root.path()); one.setContainerPath(first.path()); two.setContainerPath(second.path());
        host.setAccountSession(&hostAccount); one.setAccountSession(&firstAccount); two.setAccountSession(&secondAccount);
        QTRY_VERIFY_WITH_TIMEOUT(host.peer()->isReady() && one.peer()->isReady() && two.peer()->isReady(), 45000);
        QVERIFY(!one.localPeer()->connected() && !two.localPeer()->connected());
        for (const auto &directory : {root.path(), first.path(), second.path()}) {
            QTRY_COMPARE_WITH_TIMEOUT(read(QDir(directory).filePath("Files/host.txt")), QByteArray("host"), 60000);
            QTRY_COMPARE_WITH_TIMEOUT(read(QDir(directory).filePath("Files/first.txt")), QByteArray("first"), 60000);
            QTRY_COMPARE_WITH_TIMEOUT(read(QDir(directory).filePath("Files/second.txt")), QByteArray("second"), 60000);
        }
        // A disconnected machine retains its own changes and resumes through
        // the same account when it returns; no second sign-in or pairing input
        // is supplied. The host remains the sole authority for both changes.
        one.setRuntimeEnabled(false);
        QTRY_VERIFY_WITH_TIMEOUT(!one.peer()->isReady(), 10000);
        QVERIFY(put(first.filePath("Files/offline-first.txt"), "offline first"));
        QVERIFY(put(root.filePath("Files/offline-host.txt"), "offline host"));
        QVERIFY(!QFileInfo::exists(root.filePath("Files/offline-first.txt")));
        one.setRuntimeEnabled(true);
        QTRY_VERIFY_WITH_TIMEOUT(one.peer()->isReady(), 30000);
        for (const auto &directory : {root.path(), first.path(), second.path()}) {
            QTRY_COMPARE_WITH_TIMEOUT(read(QDir(directory).filePath("Files/offline-first.txt")), QByteArray("offline first"), 60000);
            QTRY_COMPARE_WITH_TIMEOUT(read(QDir(directory).filePath("Files/offline-host.txt")), QByteArray("offline host"), 60000);
        }
        host.setRuntimeEnabled(false); one.setRuntimeEnabled(false); two.setRuntimeEnabled(false);
    }

    // Exercise the production controller through an authenticated relay, not
    // only the adapter in isolation. The host is a synthetic loopback peer.
    void accountHostBrowseRejectsAnEmptyContinuation() {
        QTemporaryDir root(SOCIETY_TEST_DIRECTORY "/strict-account-browse-XXXXXX.societycontainer");
        QVERIFY(iiSocietyContainer::SocietyDrive::create(root.path()));
        const auto drive = iiSocietyContainer::SocietyDrive::open(root.path());
        QVERIFY(drive);
        const auto container = drive->identifier();
        AuthenticatedNetworkFixture identity; QVERIFY(identity.start(root.path()));
        RelayServer relay([&](const auto &, AuthCompletion done) {
            done({identity.principal(), QDateTime::currentDateTimeUtc().addSecs(60)});
        });
        QVERIFY(relay.listen(iiWebServer::Address::loopback()));
        PeerOptions options;
        options.relayUrl = QUrl(QString("ws://127.0.0.1:%1").arg(relay.port()));
        options.credential = "fixture-only"; options.peerId = QString(64, 'a');
        options.name = "Fixture host"; options.localEnabled = false;
        options.service = "com.iisacc.society.files";
        options.metadata = {{"containerId", container}};
        bool malformed = true; int listings = 0;
        Peer host;
        QVERIFY(host.start(options, [&](const QString &, const QJsonObject &request) {
            if (request.value("op") != "society.sync" || request.value("message").toObject().value("action") != "drive.list")
                return QJsonObject{{"ok", false}, {"error", "unsupported"}};
            ++listings;
            QJsonArray entries;
            if (!malformed) entries.append(QJsonObject{{"path", "models/visible"}, {"name", "visible"},
                {"kind", "file"}, {"size", "1"}});
            return QJsonObject{{"ok", true}, {"result", QJsonObject{{"ok", true}, {"container", container},
                {"version", "directory-v1"}, {"entries", entries}, {"nextCursor", malformed ? "later" : ""}}}};
        }));
        NetworkDriveController client(nullptr, QHostAddress::LocalHost);
        client.setContainerPath(root.path()); client.setAccountSession(identity.clientAccount.get());
        options.peerId = QString(64, 'b'); options.name = "Fixture client";
        QVERIFY(client.startSession(options));
        QTRY_VERIFY_WITH_TIMEOUT(host.isReady() && client.connected(), 15000);
        QTRY_COMPARE_WITH_TIMEOUT(client.hosts().size(), 1, 15000);
        client.browseContainer(QString(64, 'a'), "models");
        QTRY_COMPARE_WITH_TIMEOUT(listings, 1, 15000);
        QTRY_COMPARE_WITH_TIMEOUT(client.status(), QStringLiteral("invalid_host_listing"), 15000);
        QVERIFY(client.entries().isEmpty()); QVERIFY(client.nextCursor().isEmpty());
        malformed = false;
        client.browseContainer(QString(64, 'a'), "models");
        QTRY_COMPARE_WITH_TIMEOUT(listings, 2, 15000);
        QTRY_VERIFY_WITH_TIMEOUT(!client.busy(), 15000);
        QCOMPARE(client.entries().size(), 1);
        QCOMPARE(client.entries().first().toMap().value("name").toString(), QStringLiteral("visible"));
        client.disconnectSession(); host.stop();
    }

    // Several account clients may follow one host simultaneously. Changes from
    // either replica must pass through that host before reaching the other.
    void threeDesktopsSynchronizeThroughOneAccountHost() {
        const auto previous = qgetenv("SOCIETY_TEST_ACCOUNT_DISCOVERY");
        qputenv("SOCIETY_TEST_ACCOUNT_DISCOVERY", "1");
        const auto restore = qScopeGuard([&] { if (previous.isNull()) qunsetenv("SOCIETY_TEST_ACCOUNT_DISCOVERY"); else qputenv("SOCIETY_TEST_ACCOUNT_DISCOVERY", previous); });
        QTemporaryDir root(SOCIETY_TEST_DIRECTORY "/three-host-XXXXXX.societycontainer");
        QTemporaryDir first(SOCIETY_TEST_DIRECTORY "/three-first-XXXXXX.societycontainer");
        QTemporaryDir second(SOCIETY_TEST_DIRECTORY "/three-second-XXXXXX.societycontainer");
        QVERIFY(iiSocietyContainer::SocietyDrive::create(root.path()));
        QVERIFY(iiSocietyContainer::SocietyDrive::create(first.path()));
        QVERIFY(iiSocietyContainer::SocietyDrive::create(second.path()));
        const auto put = [](const QString &path, const QByteArray &bytes) {
            QFile file(path); return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
        };
        const auto read = [](const QString &path) {
            QFile file(path); return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
        };
        QVERIFY(put(root.filePath("Files/host.txt"), "host"));
        QVERIFY(put(first.filePath("Files/first.txt"), "first"));
        QVERIFY(put(second.filePath("Files/second.txt"), "second"));
        AuthenticatedNetworkFixture identity; QVERIFY(identity.start(root.path(), true));
        MemorySessionStore thirdStore; AccountController third(identity.authority.url(), &thirdStore, nullptr);
        auto thirdDevice = third.manager()->deviceInfo(); thirdDevice["id"] = QString(64, 'c');
        QVERIFY(third.manager()->setDeviceInfo(thirdDevice));
        QSignalSpy restored(&third, &AccountController::pairingStateRestored);
        QVERIFY(third.login("builder@example.com", "FixtureOnly1!"));
        QTRY_VERIFY_WITH_TIMEOUT(third.signedIn() && !third.busy() && !restored.isEmpty(), 10000);
        third.requestPairingCredentials(); QTRY_VERIFY_WITH_TIMEOUT(!third.pairingCredentials().isEmpty(), 10000);
        identity.hostAccount->setAutomaticPairingEnabled(true);
        identity.clientAccount->setAutomaticPairingEnabled(true);
        third.setAutomaticPairingEnabled(true);
        FakeDiscoveryService hostDiscovery, firstDiscovery, secondDiscovery;
        NetworkDriveController host(&hostDiscovery, QHostAddress::LocalHost);
        NetworkDriveController one(&firstDiscovery, QHostAddress::LocalHost);
        NetworkDriveController two(&secondDiscovery, QHostAddress::LocalHost);
        for (auto *network : {&host, &one, &two}) network->setDesktopAccountReplicaEnabled(true);
        host.setContainerPath(root.path()); one.setContainerPath(first.path()); two.setContainerPath(second.path());
        host.setAccountSession(identity.hostAccount.get()); one.setAccountSession(identity.clientAccount.get()); two.setAccountSession(&third);
        QTimer announce;
        connect(&announce, &QTimer::timeout, this, [&] {
            hostDiscovery.announceTo(firstDiscovery); hostDiscovery.announceTo(secondDiscovery);
            firstDiscovery.announceTo(hostDiscovery); secondDiscovery.announceTo(hostDiscovery);
        });
        announce.start(100);
        QTRY_VERIFY_WITH_TIMEOUT(one.localPeer()->connected() && two.localPeer()->connected(), 45000);
        QTRY_VERIFY_WITH_TIMEOUT(host.localPeer()->pairedDeviceIds().size() == 2, 30000);
        for (const auto &directory : {root.path(), first.path(), second.path()}) {
            QTRY_COMPARE_WITH_TIMEOUT(read(QDir(directory).filePath("Files/host.txt")), QByteArray("host"), 60000);
            QTRY_COMPARE_WITH_TIMEOUT(read(QDir(directory).filePath("Files/first.txt")), QByteArray("first"), 60000);
            QTRY_COMPARE_WITH_TIMEOUT(read(QDir(directory).filePath("Files/second.txt")), QByteArray("second"), 60000);
        }
        announce.stop(); host.setRuntimeEnabled(false); one.setRuntimeEnabled(false); two.setRuntimeEnabled(false);
    }

    // A temporary failure of the relay's account verifier must not strand a
    // signed-in host or client. The test owns both containers and publishes no
    // LAN routes, so recovery must use the account-managed relay alone.
    void managedRelayRecoversAfterAccountVerifierOutage() {
        const auto previous = qgetenv("SOCIETY_TEST_ACCOUNT_DISCOVERY");
        qputenv("SOCIETY_TEST_ACCOUNT_DISCOVERY", "1");
        const auto restore = qScopeGuard([&] { if (previous.isNull()) qunsetenv("SOCIETY_TEST_ACCOUNT_DISCOVERY"); else qputenv("SOCIETY_TEST_ACCOUNT_DISCOVERY", previous); });
        QTemporaryDir root(SOCIETY_TEST_DIRECTORY "/recovered-relay-host-XXXXXX.societycontainer");
        QTemporaryDir local(SOCIETY_TEST_DIRECTORY "/recovered-relay-client-XXXXXX.societycontainer");
        QVERIFY(iiSocietyContainer::SocietyDrive::create(root.path()));
        QVERIFY(iiSocietyContainer::SocietyDrive::create(local.path()));
        QFile source(root.filePath("Models/recovered.bin")); QVERIFY(source.open(QIODevice::WriteOnly));
        QCOMPARE(source.write("recovered account relay"), qint64(23)); source.close();
        AuthenticatedNetworkFixture identity;
        bool verifierAvailable = false; int attempts = 0;
        DeviceAuthenticator verify = [&](const QByteArray &cookie, DeviceAuthCompletion done) {
            ++attempts; QString device;
            if (verifierAvailable) for (const auto id : {'a', 'b'}) {
                const auto candidate = QString(64, QLatin1Char(id));
                if (cookie.contains("iisacc_auth_id=fixture-" + candidate.toUtf8())) device = candidate;
            }
            done({{device.isEmpty() ? QString() : identity.principal(), QDateTime::currentDateTimeUtc().addSecs(60)}, device});
        };
        RelayServer relay(verify, RelayServer::DeviceBound); QVERIFY(relay.listen(iiWebServer::Address::loopback()));
        identity.authority.relayPort = relay.port(); identity.authority.relayPath = "/Account/SocietyRelay";
        identity.authority.distinctDeviceCookies = true; QVERIFY(identity.start(root.path(), true));
        identity.hostAccount->setAutomaticPairingEnabled(true); identity.clientAccount->setAutomaticPairingEnabled(true);
        FakeDiscoveryService hostDiscovery, clientDiscovery;
        NetworkDriveController host(&hostDiscovery, QHostAddress::LocalHost);
        MobileNetworkDevice client(&clientDiscovery, QHostAddress::LocalHost);
        host.setDesktopAccountReplicaEnabled(true);
        host.setContainerPath(root.path()); client.setContainerPath(local.path());
        host.setAccountSession(identity.hostAccount.get()); client.setAccountSession(identity.clientAccount.get());
        QTRY_VERIFY_WITH_TIMEOUT(!host.peer()->errorString().isEmpty() && !client.peer()->errorString().isEmpty(), 15000);
        QVERIFY(!host.peer()->isReady() && !client.peer()->isReady());
        verifierAvailable = true;
        QTRY_VERIFY_WITH_TIMEOUT(host.peer()->isReady() && client.peer()->isReady(), 20000);
        QVERIFY(attempts >= 4); QVERIFY(!client.localPeer()->connected());
        QTRY_VERIFY_WITH_TIMEOUT(client.hostConnectionReady(), 60000);
        client.browseContainer(QString(64, 'a'), "models"); QTRY_VERIFY_WITH_TIMEOUT(!client.busy(), 30000);
        QSignalSpy saved(&client, &NetworkDriveController::downloadFinished);
        client.downloadToFiles("models/recovered.bin"); QTRY_COMPARE_WITH_TIMEOUT(saved.size(), 1, 30000);
        QFile copy(local.filePath("Files/recovered.bin")); QVERIFY(copy.open(QIODevice::ReadOnly));
        QCOMPARE(copy.readAll(), QByteArray("recovered account relay"));
        client.setRuntimeEnabled(false); host.setRuntimeEnabled(false);
    }

    // A client-only device upgrades its cached account proof without a URL or
    // code and reads the registered host through the device-bound relay.
    void managedRelayClientOnlyReadsTheRegisteredHost() {
        const auto previous = qgetenv("SOCIETY_TEST_ACCOUNT_DISCOVERY");
        qputenv("SOCIETY_TEST_ACCOUNT_DISCOVERY", "1");
        const auto restore = qScopeGuard([&] { if (previous.isNull()) qunsetenv("SOCIETY_TEST_ACCOUNT_DISCOVERY"); else qputenv("SOCIETY_TEST_ACCOUNT_DISCOVERY", previous); });
        QTemporaryDir root(SOCIETY_TEST_DIRECTORY "/managed-mobile-host-XXXXXX.societycontainer");
        QTemporaryDir local(SOCIETY_TEST_DIRECTORY "/managed-mobile-client-XXXXXX.societycontainer");
        QVERIFY(iiSocietyContainer::SocietyDrive::create(root.path()));
        QVERIFY(iiSocietyContainer::SocietyDrive::create(local.path()));
        const QByteArray payload(700123, 'm');
        QFile source(root.filePath("Models/relay-model.bin")); QVERIFY(source.open(QIODevice::WriteOnly));
        QCOMPARE(source.write(payload), qint64(payload.size())); source.close();

        AuthenticatedNetworkFixture identity;
        DeviceAuthenticator verify = [&](const QByteArray &cookie, DeviceAuthCompletion done) {
            QString device;
            for (const auto id : {'a', 'b'}) {
                const auto candidate = QString(64, QLatin1Char(id));
                if (cookie.contains("iisacc_auth_id=fixture-" + candidate.toUtf8())) device = candidate;
            }
            done({{device.isEmpty() ? QString() : identity.principal(), QDateTime::currentDateTimeUtc().addSecs(60)}, device});
        };
        RelayServer relay(verify, RelayServer::DeviceBound); QVERIFY(relay.listen(iiWebServer::Address::loopback()));
        identity.authority.relayPort = relay.port(); identity.authority.distinctDeviceCookies = true;
        QVERIFY(identity.start(root.path(), true));
        QVERIFY(!identity.clientAccount->pairingCredentials().contains("relayEndpoint"));
        identity.authority.relayPath = "/Account/SocietyRelay";
        identity.hostAccount->setAutomaticPairingEnabled(true); identity.clientAccount->setAutomaticPairingEnabled(true);
        FakeDiscoveryService hostDiscovery, mobileDiscovery;
        NetworkDriveController host(&hostDiscovery, QHostAddress::LocalHost);
        MobileNetworkDevice mobile(&mobileDiscovery, QHostAddress::LocalHost);
        host.setDesktopAccountReplicaEnabled(true);
        host.setContainerPath(root.path());
        host.setAccountSession(identity.hostAccount.get());
        QVERIFY(!bindClientReplication(host, *identity.hostAccount, root.path()));
        QVERIFY(!bindClientReplication(mobile, *identity.clientAccount, {}));
        QVERIFY(bindClientReplication(mobile, *identity.clientAccount, local.path()));
        QCOMPARE(mobile.containerPath(), local.path());
        QCOMPARE(mobile.accountSession(), identity.clientAccount.get());
        QTRY_VERIFY_WITH_TIMEOUT(host.peer()->isReady() && mobile.peer()->isReady(), 30000);
        QVERIFY(!mobile.localPeer()->connected());
        QTRY_VERIFY_WITH_TIMEOUT(mobile.hostConnectionReady(), 60000);
        mobile.browseContainer(QString(64, 'a'), "models");
        QTRY_VERIFY_WITH_TIMEOUT(!mobile.busy(), 30000);
        const auto entries = mobile.entries();
        QVERIFY(std::any_of(entries.cbegin(), entries.cend(), [](const auto &entry) {
            return entry.toMap().value("name").toString() == QLatin1String("relay-model.bin");
        }));
        QSignalSpy saved(&mobile, &NetworkDriveController::downloadFinished);
        mobile.downloadToFiles("models/relay-model.bin"); QTRY_COMPARE_WITH_TIMEOUT(saved.size(), 1, 30000);
        QFile copy(local.filePath("Files/relay-model.bin")); QVERIFY(copy.open(QIODevice::ReadOnly));
        QCOMPARE(copy.readAll(), payload);
        mobile.setRuntimeEnabled(false); host.setRuntimeEnabled(false);
    }

    // The account authority advertises a same-origin relay. One client joins
    // directly on the LAN while another has no LAN route; neither supplies a
    // server address, code, or credential outside the account session.
    void accountDiscoveryKeepsLanAndRelayAvailableTogether() {
        const auto previous = qgetenv("SOCIETY_TEST_ACCOUNT_DISCOVERY");
        qputenv("SOCIETY_TEST_ACCOUNT_DISCOVERY", "1");
        const auto restore = qScopeGuard([&] { if (previous.isNull()) qunsetenv("SOCIETY_TEST_ACCOUNT_DISCOVERY"); else qputenv("SOCIETY_TEST_ACCOUNT_DISCOVERY", previous); });
        QTemporaryDir root(SOCIETY_TEST_DIRECTORY "/account-relay-host-XXXXXX.societycontainer");
        QTemporaryDir local(SOCIETY_TEST_DIRECTORY "/account-relay-local-XXXXXX.societycontainer");
        QTemporaryDir remote(SOCIETY_TEST_DIRECTORY "/account-relay-remote-XXXXXX.societycontainer");
        QVERIFY(iiSocietyContainer::SocietyDrive::create(root.path()));
        QVERIFY(iiSocietyContainer::SocietyDrive::create(local.path()));
        QVERIFY(iiSocietyContainer::SocietyDrive::create(remote.path()));
        const auto put = [](const QString &path, const QByteArray &bytes) {
            QFile file(path); return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
        };
        const auto read = [](const QString &path) {
            QFile file(path); return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
        };
        QVERIFY(put(root.filePath("Files/host.txt"), "host"));
        QVERIFY(put(local.filePath("Files/lan.txt"), "lan"));
        QVERIFY(put(remote.filePath("Files/remote.txt"), "remote"));
        AuthenticatedNetworkFixture identity;
        DeviceAuthenticator verify = [&](const QByteArray &cookie, DeviceAuthCompletion done) {
            QString device;
            for (const auto id : {'a', 'b', 'c'}) {
                const auto candidate = QString(64, QLatin1Char(id));
                if (cookie.contains("iisacc_auth_id=fixture-" + candidate.toUtf8())) device = candidate;
            }
            done({{device.isEmpty() ? QString() : identity.principal(), QDateTime::currentDateTimeUtc().addSecs(60)}, device});
        };
        RelayServer relay(verify, RelayServer::DeviceBound); QVERIFY(relay.listen(iiWebServer::Address::loopback()));
        identity.authority.relayPath = "/Account/SocietyRelay";
        identity.authority.relayPort = relay.port(); identity.authority.distinctDeviceCookies = true;
        QVERIFY(identity.start(root.path(), true));
        MemorySessionStore thirdStore; AccountController third(identity.authority.url(), &thirdStore, nullptr);
        auto thirdDevice = third.manager()->deviceInfo(); thirdDevice["id"] = QString(64, 'c');
        QVERIFY(third.manager()->setDeviceInfo(thirdDevice));
        QSignalSpy restored(&third, &AccountController::pairingStateRestored);
        QVERIFY(third.login("builder@example.com", "FixtureOnly1!"));
        QTRY_VERIFY_WITH_TIMEOUT(third.signedIn() && !third.busy() && !restored.isEmpty(), 10000);
        third.requestPairingCredentials(); QTRY_VERIFY_WITH_TIMEOUT(!third.pairingCredentials().isEmpty(), 10000);
        identity.hostAccount->setAutomaticPairingEnabled(true);
        identity.clientAccount->setAutomaticPairingEnabled(true); third.setAutomaticPairingEnabled(true);
        FakeDiscoveryService hostDiscovery, localDiscovery, remoteDiscovery;
        NetworkDriveController host(&hostDiscovery, QHostAddress::LocalHost);
        NetworkDriveController lan(&localDiscovery, QHostAddress::LocalHost);
        NetworkDriveController wan(&remoteDiscovery, QHostAddress::LocalHost);
        for (auto *network : {&host, &lan, &wan}) network->setDesktopAccountReplicaEnabled(true);
        host.setContainerPath(root.path()); lan.setContainerPath(local.path()); wan.setContainerPath(remote.path());
        host.setAccountSession(identity.hostAccount.get()); lan.setAccountSession(identity.clientAccount.get()); wan.setAccountSession(&third);
        QTimer announce;
        connect(&announce, &QTimer::timeout, this, [&] { hostDiscovery.announceTo(localDiscovery); localDiscovery.announceTo(hostDiscovery); });
        announce.start(100);
        QTRY_VERIFY_WITH_TIMEOUT(host.peer()->isReady() && lan.peer()->isReady() && wan.peer()->isReady(), 30000);
        QTRY_VERIFY_WITH_TIMEOUT(host.localPeer()->hosting() && lan.localPeer()->connected(), 30000);
        QVERIFY(!wan.localPeer()->connected());
        for (const auto &directory : {root.path(), local.path(), remote.path()}) {
            QTRY_COMPARE_WITH_TIMEOUT(read(QDir(directory).filePath("Files/host.txt")), QByteArray("host"), 60000);
            QTRY_COMPARE_WITH_TIMEOUT(read(QDir(directory).filePath("Files/lan.txt")), QByteArray("lan"), 60000);
            QTRY_COMPARE_WITH_TIMEOUT(read(QDir(directory).filePath("Files/remote.txt")), QByteArray("remote"), 60000);
        }
        // Account-managed routing may move while these devices keep running.
        // All peers must adopt the new endpoint without a user-entered URL.
        identity.authority.relayPath = "/Account/ReplacementRelay";
        for (auto *account : {identity.hostAccount.get(), identity.clientAccount.get(), &third}) {
            auto *timer = account->findChild<QTimer *>(QStringLiteral("AccountSession.managedRelayDiscovery"));
            QVERIFY(timer); timer->start(1);
        }
        for (auto *account : {identity.hostAccount.get(), identity.clientAccount.get(), &third})
            QTRY_COMPARE_WITH_TIMEOUT(account->pairingCredentials().value("relayEndpoint").toString(),
                                      QString("/Account/ReplacementRelay"), 10000);
        QTRY_VERIFY_WITH_TIMEOUT(host.peer()->isReady() && lan.peer()->isReady() && wan.peer()->isReady(), 30000);
        QVERIFY(put(remote.filePath("Files/after-relay-change.txt"), "new route"));
        QTRY_COMPARE_WITH_TIMEOUT(read(root.filePath("Files/after-relay-change.txt")), QByteArray("new route"), 60000);
        QTRY_COMPARE_WITH_TIMEOUT(read(local.filePath("Files/after-relay-change.txt")), QByteArray("new route"), 60000);
        // Losing the managed relay must not tear down an already authenticated
        // LAN session; its later local edits still reach the same authority.
        relay.stop();
        QTRY_VERIFY_WITH_TIMEOUT(!host.peer()->isReady() && !lan.peer()->isReady(), 15000);
        QVERIFY(host.localPeer()->hosting() && lan.localPeer()->connected());
        QVERIFY(put(local.filePath("Files/lan-after-relay.txt"), "still local"));
        QTRY_COMPARE_WITH_TIMEOUT(read(root.filePath("Files/lan-after-relay.txt")), QByteArray("still local"), 60000);
        announce.stop(); host.setRuntimeEnabled(false); lan.setRuntimeEnabled(false); wan.setRuntimeEnabled(false);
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

        // The public Files root and the full-container root have the same
        // path string but different cursor authorities. Exercise a real page
        // boundary in each direction and require the new namespace's first page.
        QVERIFY(QDir().mkpath(root.filePath("Files/files")));
        QFile nested(root.filePath("Files/files/projection.txt")); QVERIFY(nested.open(QIODevice::WriteOnly));
        QCOMPARE(nested.write("projection"), qint64(10)); nested.close();
        for (int i = 0; i < 257; ++i) {
            QFile item(root.filePath(QStringLiteral("Files/page-%1.txt").arg(i, 3, 10, QLatin1Char('0'))));
            QVERIFY(item.open(QIODevice::WriteOnly)); QCOMPARE(item.write("x"), qint64(1));
        }
        const auto hostId = QString(64, 'a');
        client.browse(hostId);
        QTRY_VERIFY_WITH_TIMEOUT(!client.busy(), 30000);
        QCOMPARE(client.entries().size(), 256); QVERIFY(!client.nextCursor().isEmpty());
        const auto filesCursor = client.nextCursor();
        client.browseContainer(hostId, {}, filesCursor);
        QTRY_VERIFY_WITH_TIMEOUT(!client.busy(), 30000);
        QCOMPARE(client.entries().size(), 9); QVERIFY(client.nextCursor().isEmpty());

        client.browseContainer(hostId, "files");
        QTRY_VERIFY_WITH_TIMEOUT(!client.busy(), 30000);
        QCOMPARE(client.entries().size(), 128); QVERIFY(!client.nextCursor().isEmpty());
        const auto containerCursor = client.nextCursor();
        client.browse(hostId, "files", containerCursor);
        QTRY_VERIFY_WITH_TIMEOUT(!client.busy(), 30000);
        QCOMPARE(client.entries().size(), 1);
        QCOMPARE(client.entries().first().toMap().value("name").toString(), QString("projection.txt"));
        QVERIFY(client.nextCursor().isEmpty());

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

    // A previously paired desktop can reacquire the account's primary host
    // from its saved route even when neither discovery service announces it.
    void desktopRestoresSavedHostRouteWithoutDiscovery() {
        const auto previous = qgetenv("SOCIETY_TEST_ACCOUNT_DISCOVERY");
        qputenv("SOCIETY_TEST_ACCOUNT_DISCOVERY", "1");
        const auto restore = qScopeGuard([&] { if (previous.isNull()) qunsetenv("SOCIETY_TEST_ACCOUNT_DISCOVERY"); else qputenv("SOCIETY_TEST_ACCOUNT_DISCOVERY", previous); });
        QTemporaryDir root(SOCIETY_TEST_DIRECTORY "/desktop-resume-host-XXXXXX.societycontainer");
        QTemporaryDir local(SOCIETY_TEST_DIRECTORY "/desktop-resume-client-XXXXXX.societycontainer");
        QVERIFY(iiSocietyContainer::SocietyDrive::create(root.path()));
        QVERIFY(iiSocietyContainer::SocietyDrive::create(local.path()));
        QFile source(root.filePath("Models/reconnect.bin")); QVERIFY(source.open(QIODevice::WriteOnly));
        QCOMPARE(source.write("restored host bytes"), qint64(19)); source.close();
        QFile upload(local.filePath("Files/reconnect-upload.bin")); QVERIFY(upload.open(QIODevice::WriteOnly));
        QCOMPARE(upload.write("restored client bytes"), qint64(21)); upload.close();

        AuthenticatedNetworkFixture identity; QVERIFY(identity.start(root.path(), true));
        identity.hostAccount->setAutomaticPairingEnabled(true);
        identity.clientAccount->setAutomaticPairingEnabled(true);
        FakeDiscoveryService hostDiscovery, firstDiscovery;
        NetworkDriveController host(&hostDiscovery, QHostAddress::LocalHost);
        host.setContainerPath(root.path()); host.setAccountSession(identity.hostAccount.get());
        {
            NetworkDriveController first(&firstDiscovery, QHostAddress::LocalHost);
            first.setContainerPath(local.path()); first.setAccountSession(identity.clientAccount.get());
            QTimer announce;
            connect(&announce, &QTimer::timeout, this, [&] {
                hostDiscovery.announceTo(firstDiscovery); firstDiscovery.announceTo(hostDiscovery);
            });
            announce.start(100);
            QTRY_VERIFY_WITH_TIMEOUT(first.localPeer()->connected() && host.hosting(), 15000);
            QTRY_VERIFY_WITH_TIMEOUT(!identity.clientAccount->savedHostConnection().value("routes").toArray().isEmpty(), 10000);
            announce.stop(); first.setRuntimeEnabled(false);
            QTRY_VERIFY_WITH_TIMEOUT(!host.localPeer()->pairedDeviceIds().contains(QString(64, 'b')), 10000);
        }
        emit hostDiscovery.lost(QString(64, 'b'));
        QTRY_VERIFY(host.discovery()->devices().isEmpty());

        FakeDiscoveryService restoredDiscovery;
        NetworkDriveController restored(&restoredDiscovery, QHostAddress::LocalHost);
        restored.setContainerPath(local.path()); restored.setAccountSession(identity.clientAccount.get());
        // No announceTo() call is made after restart: the signed route
        // challenge must rediscover both peers before normal TLS pairing.
        QTRY_VERIFY_WITH_TIMEOUT(restored.localPeer()->connected() && host.hosting(), 15000);
        QTRY_VERIFY_WITH_TIMEOUT(!restored.busy() && restored.currentHost() == QString(64, 'a'), 10000);
        restored.browseContainer(QString(64, 'a'), "models");
        QTRY_VERIFY_WITH_TIMEOUT(!restored.busy(), 15000);
        QSignalSpy saved(&restored, &NetworkDriveController::downloadFinished);
        restored.downloadToFiles("models/reconnect.bin");
        QTRY_COMPARE_WITH_TIMEOUT(saved.size(), 1, 15000);
        QFile copy(local.filePath("Files/reconnect.bin")); QVERIFY(copy.open(QIODevice::ReadOnly));
        QCOMPARE(copy.readAll(), QByteArray("restored host bytes"));
        QVERIFY(restored.uploadFiles(QString(64, 'a'), {upload.fileName()}));
        QTRY_VERIFY_WITH_TIMEOUT(!restored.uploading(), 15000);
        QFile received(root.filePath("Files/reconnect-upload.bin")); QVERIFY(received.open(QIODevice::ReadOnly));
        QCOMPARE(received.readAll(), QByteArray("restored client bytes"));
        restored.setRuntimeEnabled(false); host.setRuntimeEnabled(false);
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
        // The default is the build target. An explicit absolute path also lets
        // this isolated fixture exercise the actual daemon inside a bundle.
        const auto selectedDaemon = qEnvironmentVariable("SOCIETY_TEST_DAEMON_EXECUTABLE",
                                                          QStringLiteral(SOCIETY_NETWORK_TEST_DAEMON));
        const QFileInfo selectedInfo(selectedDaemon);
        QVERIFY2(selectedInfo.isAbsolute() && selectedInfo.isFile() && selectedInfo.isExecutable(),
                 "The selected test daemon must be an absolute executable file.");
        auto daemonEnvironment = environment;
#ifdef Q_OS_MACOS
        const auto frameworks = qEnvironmentVariable("SOCIETY_TEST_DAEMON_FRAMEWORK_DIR");
        if (!frameworks.isEmpty()) {
            QVERIFY2(QDir::isAbsolutePath(frameworks) && QFileInfo(frameworks).isDir(),
                     "The selected test framework directory must be absolute and available.");
            daemonEnvironment.insert("DYLD_LIBRARY_PATH", frameworks);
        }
#endif
        daemon.setProcessEnvironment(daemonEnvironment);
        daemon.start(selectedDaemon, {"--sync", "--container", hostContainer,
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

    // A relay carries the same host-authoritative replication protocol when a
    // direct route is unavailable. Fixture credentials and the relay remain local.
    void desktopReplicasSynchronizeThroughAccountRelay() {
        QTemporaryDir root(SOCIETY_TEST_DIRECTORY "/relay-sync-host-XXXXXX.societycontainer");
        QTemporaryDir local(SOCIETY_TEST_DIRECTORY "/relay-sync-client-XXXXXX.societycontainer");
        QVERIFY(iiSocietyContainer::SocietyDrive::create(root.path()));
        QVERIFY(iiSocietyContainer::SocietyDrive::create(local.path()));
        const auto put = [](const QString &path, const QByteArray &bytes) {
            QFile file(path); return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
        };
        const auto read = [](const QString &path) {
            QFile file(path); return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
        };
        QVERIFY(put(root.filePath("Models/from-host.bin"), "host relay data"));
        QVERIFY(put(local.filePath("Files/from-client.txt"), "client relay data"));
        AuthenticatedNetworkFixture identity; QVERIFY(identity.start(root.path()));
        RelayServer relay([&](const QByteArray &credential, AuthCompletion done) {
            if (credential != "fixture-host" && credential != "fixture-client") { done({}); return; }
            done({identity.principal(), QDateTime::currentDateTimeUtc().addSecs(60)});
        });
        QVERIFY(relay.listen(iiWebServer::Address::loopback()));
        PeerOptions options; options.relayUrl = QUrl(QString("ws://127.0.0.1:%1").arg(relay.port()));
        options.credential = "fixture-host"; options.peerId = QString(64, 'a'); options.name = "Host"; options.localEnabled = false;
        NetworkDriveController host, client;
        host.setDesktopAccountReplicaEnabled(true); client.setDesktopAccountReplicaEnabled(true);
        host.setContainerPath(root.path()); client.setContainerPath(local.path());
        host.setAccountSession(identity.hostAccount.get()); client.setAccountSession(identity.clientAccount.get());
        QVERIFY(host.startSession(options));
        options.peerId = QString(64, 'b'); options.name = "Client"; options.credential = "fixture-client";
        QVERIFY(client.startSession(options));
        QTRY_VERIFY_WITH_TIMEOUT(host.hosting() && client.connected(), 15000);
        QTRY_COMPARE_WITH_TIMEOUT(read(root.filePath("Files/from-client.txt")), QByteArray("client relay data"), 60000);
        QTRY_COMPARE_WITH_TIMEOUT(read(local.filePath("Models/from-host.bin")), QByteArray("host relay data"), 60000);
        client.disconnectSession(); host.disconnectSession();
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
    // Account observers may enter a nested event loop before the controller's
    // own change slot closes its old LAN listener. Requests during that window
    // must use the already-updated account authority, not the old selection.
    void lanHostRejectsRequestsAfterRegisteredContainerChanges() {
        QTemporaryDir original(SOCIETY_TEST_DIRECTORY "/host-account-original-XXXXXX.societycontainer");
        QTemporaryDir replacement(SOCIETY_TEST_DIRECTORY "/host-account-replacement-XXXXXX.societycontainer");
        QVERIFY(original.isValid() && replacement.isValid());
        QVERIFY(iiSocietyContainer::SocietyDrive::create(original.path()));
        QVERIFY(iiSocietyContainer::SocietyDrive::create(replacement.path()));
        QFile source(original.filePath("Files/example.txt"));
        QVERIFY(source.open(QIODevice::WriteOnly));
        QCOMPARE(source.write("original bytes"), qint64(14)); source.close();

        AuthenticatedNetworkFixture identity; QVERIFY(identity.start(original.path(), true));
        NetworkDriveController host(nullptr, QHostAddress::LocalHost);
        LanPeer client;
        const auto proof = identity.clientAccount->pairingCredentials();
        client.setPairingAuthentication([proof](const auto &context) { return SocietyPairingCredentials::sign(proof, context); },
            [proof](const auto &context, const auto &signature) { return SocietyPairingCredentials::verify(proof, context, signature); });
        QSignalSpy replies(&client, &LanPeer::completed);
        const auto hostId = QString(64, 'a');
        const auto replacementId = iiSocietyContainer::SocietyDrive::open(replacement.path())->identifier();
        bool armed = false, observed = false, connectedDuringChange = false;
        QString readId, writeId;
        QJsonObject readResult, writeResult;
        QObject observer;
        // Register before the network controller so the account has changed
        // while the controller has not yet received its change notification.
        connect(identity.hostAccount.get(), &AccountController::changed, &observer, [&] {
            if (!armed || identity.hostAccount->manager()->account()->societyContainerDrive().value("containerId").toString() != replacementId) return;
            armed = false; observed = true;
            connectedDuringChange = client.connected() && host.localPeer()->hosting();
            readId = client.request(hostId, {{"op", "read"}, {"path", "example.txt"}, {"offset", "0"}});
            writeId = client.request(hostId, {{"op", "write"}, {"path", "stale-write.txt"}, {"data", "c3RhbGU="}});
            QElapsedTimer deadline; deadline.start();
            while (deadline.elapsed() < 10000 && (readResult.isEmpty() || writeResult.isEmpty())) {
                for (const auto &row : replies) {
                    if (row[0].toString() == readId) readResult = row[1].toJsonObject();
                    if (row[0].toString() == writeId) writeResult = row[1].toJsonObject();
                }
                if (readResult.isEmpty() || writeResult.isEmpty()) QTest::qWait(10);
            }
        });

        host.setContainerPath(original.path()); host.setAccountSession(identity.hostAccount.get());
        QVERIFY(host.startLocalHost());
        QVERIFY(client.join(host.localPeer()->createOffer(), QString(64, 'b'), "Account fixture"));
        QTRY_VERIFY_WITH_TIMEOUT(client.connected() && host.localPeer()->hosting(), 15000);
        const auto baseline = client.request(hostId, {{"op", "read"}, {"path", "example.txt"}, {"offset", "0"}});
        QVERIFY(!baseline.isEmpty()); QTRY_VERIFY_WITH_TIMEOUT(!replies.isEmpty(), 10000);
        QCOMPARE(replies.last()[0].toString(), baseline);
        QVERIFY(replies.last()[1].toJsonObject().value("ok").toBool());
        QCOMPARE(QByteArray::fromBase64(replies.last()[1].toJsonObject().value("data").toString().toLatin1()), QByteArray("original bytes"));
        replies.clear();

        QVERIFY(registerFixtureContainer(identity.authority, replacement.path(), hostId));
        armed = true;
        bool refreshStarted = false;
        QTRY_VERIFY_WITH_TIMEOUT(refreshStarted || (refreshStarted = identity.hostAccount->manager()->refreshContainerDrive()), 10000);
        QTRY_VERIFY_WITH_TIMEOUT(observed, 15000);
        QVERIFY(connectedDuringChange);
        QVERIFY(!readId.isEmpty() && !writeId.isEmpty());
        QVERIFY(!readResult.isEmpty() && !writeResult.isEmpty());
        QVERIFY(!readResult.value("ok").toBool());
        QVERIFY(!writeResult.value("ok").toBool());
        QVERIFY(readResult.value("data").isUndefined());
        QVERIFY(!QFileInfo::exists(original.filePath("Files/stale-write.txt")));
        QVERIFY(source.open(QIODevice::ReadOnly)); QCOMPARE(source.readAll(), QByteArray("original bytes"));
        client.stop(); host.disconnectSession();
    }
    // A direct stop observer may process network events before the old relay
    // has closed. No previous handler may serve the retired authority then.
    void relayHostRejectsRequestsDuringTransportRetirement_data() {
        QTest::addColumn<int>("transition");
        QTest::newRow("runtime-disabled") << 0;
        QTest::newRow("container-changed") << 1;
        QTest::newRow("account-replaced") << 2;
        QTest::newRow("disconnect") << 3;
    }
    void relayHostRejectsRequestsDuringTransportRetirement() {
        QFETCH(int, transition);
        QTemporaryDir original(SOCIETY_TEST_DIRECTORY "/relay-retiring-original-XXXXXX.societycontainer");
        QTemporaryDir replacement(SOCIETY_TEST_DIRECTORY "/relay-retiring-replacement-XXXXXX.societycontainer");
        QVERIFY(original.isValid() && replacement.isValid());
        QVERIFY(iiSocietyContainer::SocietyDrive::create(original.path()));
        QVERIFY(iiSocietyContainer::SocietyDrive::create(replacement.path()));
        QFile source(original.filePath("Files/example.txt"));
        QVERIFY(source.open(QIODevice::WriteOnly));
        QCOMPARE(source.write("original bytes"), qint64(14)); source.close();

        AuthenticatedNetworkFixture identity; QVERIFY(identity.start(original.path()));
        RelayServer relay([&](const auto &, AuthCompletion done) {
            done({identity.principal(), QDateTime::currentDateTimeUtc().addSecs(60)});
        });
        QVERIFY(relay.listen(iiWebServer::Address::loopback()));
        PeerOptions options; options.relayUrl = QUrl(QString("ws://127.0.0.1:%1").arg(relay.port()));
        options.credential = "fixture-host"; options.peerId = QString(64, 'a'); options.name = "Host";
        options.localEnabled = false; options.service = "com.iisacc.society.files";
        NetworkDriveController host(nullptr, QHostAddress::LocalHost);
        host.setContainerPath(original.path()); host.setAccountSession(identity.hostAccount.get());
        QVERIFY(host.startSession(options));
        Peer client; options.credential = "fixture-client"; options.peerId = QString(64, 'b');
        options.name = "Client"; options.hostFiles = false;
        QVERIFY(client.start(options));
        QSignalSpy replies(&client, &Peer::completed);
        QTRY_VERIFY_WITH_TIMEOUT(host.peer()->isReady() && client.isReady(), 15000);
        QTRY_COMPARE_WITH_TIMEOUT(client.peers().size(), 1, 15000);
        const auto hostId = QString(64, 'a');
        const auto baseline = client.request(hostId, {{"op", "read"}, {"path", "example.txt"}, {"offset", "0"}});
        QVERIFY(!baseline.isEmpty()); QTRY_VERIFY_WITH_TIMEOUT(!replies.isEmpty(), 10000);
        QCOMPARE(replies.last()[0].toString(), baseline);
        QVERIFY(replies.last()[1].toJsonObject().value("ok").toBool());
        QCOMPARE(QByteArray::fromBase64(replies.last()[1].toJsonObject().value("data").toString().toLatin1()), QByteArray("original bytes"));
        replies.clear();

        const auto baselineWrite = client.request(hostId, {{"op", "write"}, {"path", "baseline-write.txt"}, {"data", "c3RhbGU="}});
        QVERIFY(!baselineWrite.isEmpty()); QTRY_VERIFY_WITH_TIMEOUT(!replies.isEmpty(), 10000);
        QCOMPARE(replies.last()[0].toString(), baselineWrite);
        QVERIFY(replies.last()[1].toJsonObject().value("ok").toBool());
        QFile baselineFile(original.filePath("Files/baseline-write.txt")); QVERIFY(baselineFile.open(QIODevice::ReadOnly));
        QCOMPARE(baselineFile.readAll(), QByteArray("stale")); baselineFile.close(); replies.clear();

        bool armed = false, observed = false, connectedDuringStop = false;
        QString readId, writeId; QJsonObject readResult, writeResult;
        QObject observer;
        connect(&host, &NetworkDriveController::transportStopped, &observer, [&] {
            if (!armed) return;
            armed = false; observed = true;
            connectedDuringStop = host.peer()->isReady() && client.isReady();
            readId = client.request(hostId, {{"op", "read"}, {"path", "example.txt"}, {"offset", "0"}});
            writeId = client.request(hostId, {{"op", "write"}, {"path", "retired-write.txt"}, {"data", "c3RhbGU="}});
            QElapsedTimer deadline; deadline.start();
            while (deadline.elapsed() < 10000 && (readResult.isEmpty() || writeResult.isEmpty())) {
                for (const auto &row : replies) {
                    if (row[0].toString() == readId) readResult = row[1].toJsonObject();
                    if (row[0].toString() == writeId) writeResult = row[1].toJsonObject();
                }
                if (readResult.isEmpty() || writeResult.isEmpty()) QTest::qWait(10);
            }
        });
        armed = true;
        if (transition == 0) host.setRuntimeEnabled(false);
        else if (transition == 1) host.setContainerPath(replacement.path());
        else if (transition == 2) host.setAccountSession(identity.clientAccount.get());
        else host.disconnectSession();
        QVERIFY(observed && connectedDuringStop);
        QVERIFY(!readId.isEmpty() && !writeId.isEmpty());
        QVERIFY(!readResult.isEmpty() && !writeResult.isEmpty());
        QVERIFY2(!readResult.value("ok").toBool() && !writeResult.value("ok").toBool(),
            qPrintable(QString("retired read ok=%1; write ok=%2").arg(readResult.value("ok").toBool()).arg(writeResult.value("ok").toBool())));
        QVERIFY(readResult.value("data").isUndefined());
        QVERIFY(!QFileInfo::exists(original.filePath("Files/retired-write.txt")));
        QVERIFY(source.open(QIODevice::ReadOnly)); QCOMPARE(source.readAll(), QByteArray("original bytes"));
        client.stop(); host.disconnectSession();
    }

    // An explicit disconnect retires the LAN handler before stop observers
    // can run a nested event loop, even when the account itself is unchanged.
    void lanHostRejectsRequestsDuringExplicitDisconnect() {
        QTemporaryDir root(SOCIETY_TEST_DIRECTORY "/lan-retiring-XXXXXX.societycontainer");
        QVERIFY(root.isValid()); QVERIFY(iiSocietyContainer::SocietyDrive::create(root.path()));
        QFile source(root.filePath("Files/example.txt")); QVERIFY(source.open(QIODevice::WriteOnly));
        QCOMPARE(source.write("original bytes"), qint64(14)); source.close();
        AuthenticatedNetworkFixture identity; QVERIFY(identity.start(root.path(), true));
        NetworkDriveController host(nullptr, QHostAddress::LocalHost);
        host.setContainerPath(root.path()); host.setAccountSession(identity.hostAccount.get());
        LanPeer client; const auto proof = identity.clientAccount->pairingCredentials();
        client.setPairingAuthentication([proof](const auto &context) { return SocietyPairingCredentials::sign(proof, context); },
            [proof](const auto &context, const auto &signature) { return SocietyPairingCredentials::verify(proof, context, signature); });
        QSignalSpy replies(&client, &LanPeer::completed);
        QVERIFY(host.startLocalHost());
        QVERIFY(client.join(host.localPeer()->createOffer(), QString(64, 'b'), "Account fixture"));
        QTRY_VERIFY_WITH_TIMEOUT(client.connected() && host.localPeer()->hosting(), 15000);
        const auto hostId = QString(64, 'a');
        const auto baseline = client.request(hostId, {{"op", "read"}, {"path", "example.txt"}, {"offset", "0"}});
        QVERIFY(!baseline.isEmpty()); QTRY_VERIFY_WITH_TIMEOUT(!replies.isEmpty(), 10000);
        QCOMPARE(replies.last()[0].toString(), baseline);
        QVERIFY(replies.last()[1].toJsonObject().value("ok").toBool());
        replies.clear();

        const auto baselineWrite = client.request(hostId, {{"op", "write"}, {"path", "baseline-write.txt"}, {"data", "c3RhbGU="}});
        QVERIFY(!baselineWrite.isEmpty()); QTRY_VERIFY_WITH_TIMEOUT(!replies.isEmpty(), 10000);
        QCOMPARE(replies.last()[0].toString(), baselineWrite);
        QVERIFY(replies.last()[1].toJsonObject().value("ok").toBool());
        QFile baselineFile(root.filePath("Files/baseline-write.txt")); QVERIFY(baselineFile.open(QIODevice::ReadOnly));
        QCOMPARE(baselineFile.readAll(), QByteArray("stale")); baselineFile.close(); replies.clear();

        bool armed = false, observed = false, connectedDuringStop = false;
        QString readId, writeId; QJsonObject readResult, writeResult;
        QObject observer;
        connect(&host, &NetworkDriveController::transportStopped, &observer, [&] {
            if (!armed) return;
            armed = false; observed = true;
            connectedDuringStop = client.connected() && host.localPeer()->hosting();
            readId = client.request(hostId, {{"op", "read"}, {"path", "example.txt"}, {"offset", "0"}});
            writeId = client.request(hostId, {{"op", "write"}, {"path", "retired-write.txt"}, {"data", "c3RhbGU="}});
            QElapsedTimer deadline; deadline.start();
            while (deadline.elapsed() < 10000 && (readResult.isEmpty() || writeResult.isEmpty())) {
                for (const auto &row : replies) {
                    if (row[0].toString() == readId) readResult = row[1].toJsonObject();
                    if (row[0].toString() == writeId) writeResult = row[1].toJsonObject();
                }
                if (readResult.isEmpty() || writeResult.isEmpty()) QTest::qWait(10);
            }
        });
        armed = true; host.disconnectSession();
        QVERIFY(observed && connectedDuringStop);
        QVERIFY(!readId.isEmpty() && !writeId.isEmpty());
        QVERIFY(!readResult.isEmpty() && !writeResult.isEmpty());
        QVERIFY2(!readResult.value("ok").toBool() && !writeResult.value("ok").toBool(),
            qPrintable(QString("retired read ok=%1; write ok=%2").arg(readResult.value("ok").toBool()).arg(writeResult.value("ok").toBool())));
        QVERIFY(readResult.value("data").isUndefined());
        QVERIFY(!QFileInfo::exists(root.filePath("Files/retired-write.txt")));
        QVERIFY(source.open(QIODevice::ReadOnly)); QCOMPARE(source.readAll(), QByteArray("original bytes"));
        client.stop();
    }
    // A newer request may retain the already paired LAN host while an older
    // transition is stopping. Once that transition returns, the retained
    // handler must still serve the same authenticated account and container.
    void lanHostKeepsRequestsWhenNewerStartCancelsRetirement() {
        QTemporaryDir root(SOCIETY_TEST_DIRECTORY "/lan-retirement-cancelled-XXXXXX.societycontainer");
        QVERIFY(root.isValid()); QVERIFY(iiSocietyContainer::SocietyDrive::create(root.path()));
        QFile source(root.filePath("Files/example.txt")); QVERIFY(source.open(QIODevice::WriteOnly));
        QCOMPARE(source.write("original bytes"), qint64(14)); source.close();
        AuthenticatedNetworkFixture identity; QVERIFY(identity.start(root.path(), true));
        NetworkDriveController host(nullptr, QHostAddress::LocalHost);
        host.setContainerPath(root.path()); host.setAccountSession(identity.hostAccount.get());
        LanPeer client; const auto proof = identity.clientAccount->pairingCredentials();
        client.setPairingAuthentication([proof](const auto &context) { return SocietyPairingCredentials::sign(proof, context); },
            [proof](const auto &context, const auto &signature) { return SocietyPairingCredentials::verify(proof, context, signature); });
        QSignalSpy replies(&client, &LanPeer::completed);
        QVERIFY(host.startLocalHost());
        QVERIFY(client.join(host.localPeer()->createOffer(), QString(64, 'b'), "Account fixture"));
        QTRY_VERIFY_WITH_TIMEOUT(client.connected() && host.localPeer()->hosting(), 15000);
        const auto hostId = QString(64, 'a');
        const auto baseline = client.request(hostId, {{"op", "read"}, {"path", "example.txt"}, {"offset", "0"}});
        QVERIFY(!baseline.isEmpty()); QTRY_VERIFY_WITH_TIMEOUT(!replies.isEmpty(), 10000);
        QCOMPARE(replies.last()[0].toString(), baseline);
        QVERIFY(replies.last()[1].toJsonObject().value("ok").toBool()); replies.clear();

        bool armed = true, retained = false;
        QObject observer;
        connect(&host, &NetworkDriveController::transportStopped, &observer, [&] {
            if (!armed) return;
            armed = false; retained = host.startLocalHost();
        });
        PeerOptions superseded;
        superseded.relayUrl = QUrl("ws://127.0.0.1:1"); superseded.credential = "fixture-only";
        superseded.peerId = hostId; superseded.name = "Superseded"; superseded.localEnabled = false;
        QVERIFY(!host.startSession(superseded));
        QVERIFY(!armed && retained && host.localPeer()->hosting() && client.connected());

        const auto read = client.request(hostId, {{"op", "read"}, {"path", "example.txt"}, {"offset", "0"}});
        QVERIFY(!read.isEmpty()); QTRY_VERIFY_WITH_TIMEOUT(!replies.isEmpty(), 10000);
        QCOMPARE(replies.last()[0].toString(), read);
        QVERIFY(replies.last()[1].toJsonObject().value("ok").toBool());
        QCOMPARE(QByteArray::fromBase64(replies.last()[1].toJsonObject().value("data").toString().toLatin1()), QByteArray("original bytes"));
        replies.clear();
        const auto write = client.request(hostId, {{"op", "write"}, {"path", "after-cancel.txt"}, {"data", "bmV3"}});
        QVERIFY(!write.isEmpty()); QTRY_VERIFY_WITH_TIMEOUT(!replies.isEmpty(), 10000);
        QCOMPARE(replies.last()[0].toString(), write);
        QVERIFY(replies.last()[1].toJsonObject().value("ok").toBool());
        QFile saved(root.filePath("Files/after-cancel.txt")); QVERIFY(saved.open(QIODevice::ReadOnly));
        QCOMPARE(saved.readAll(), QByteArray("new"));
        client.stop(); host.disconnectSession();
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
