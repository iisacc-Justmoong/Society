#include "AccountServer.h"
#include "Daemon/AccountDriveRegistration.h"
#include <iiAccountManager>
#include <iiSocietyContainer>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

// Exercises the host-registration lifecycle with a loopback authority and a
// disposable container. The fixture owns all network and storage state for
// the duration of each case and never uses a real account or container.
class AccountDriveRegistrationTests final : public QObject {
    Q_OBJECT

private slots:
    // Both operations replace the in-flight partial request. The fixture
    // models interruption before and after the authority commits the write.
    void interruptedRegistrationCanRetry_data() {
        QTest::addColumn<bool>("signOut");
        QTest::addColumn<bool>("alreadyCommitted");
        QTest::newRow("account-refresh-before-commit") << false << false;
        QTest::newRow("sign-out-before-commit") << true << false;
        QTest::newRow("account-refresh-after-commit") << false << true;
        QTest::newRow("sign-out-after-commit") << true << true;
    }

    // Verify retry after an uncommitted write and preserve a committed write
    // whose response was lost. Every request remains bound to the fixture host.
    void interruptedRegistrationCanRetry() {
        QFETCH(bool, signOut);
        QFETCH(bool, alreadyCommitted);
        QTemporaryDir directory(QStringLiteral(SOCIETY_TEST_DIRECTORY "/registration-XXXXXX.societycontainer"));
        QVERIFY(directory.isValid());
        QVERIFY(iiSocietyContainer::SocietyDrive::create(directory.path()));
        const auto drive = iiSocietyContainer::SocietyDrive::open(directory.path());
        QVERIFY(drive);
        const auto identifier = drive->identifier();
        QVERIFY(!identifier.isEmpty());

        AccountServer authority;
        QVERIFY(authority.server.listen(QHostAddress::LocalHost));
        iisacc::accounts::AccountManager manager(authority.url());
        QVERIFY(manager.setDeviceInfo({{"id", QString(64, 'a')}, {"type", "pc"},
            {"name", "Fixture Host"}, {"platform", "fixture"}, {"osVersion", "1"},
            {"appId", "com.example.society-test"}, {"appVersion", "1"}}));

        bool firstRead = true;
        connect(&manager, &iisacc::accounts::AccountManager::containerDriveSynchronized, &manager, [&] {
            if (firstRead) { firstRead = false; authority.hang = true; }
        });
        AccountDriveRegistration registration(&manager, [&] { return directory.path(); });
        manager.setContainerDriveSyncEnabled(true);
        QVERIFY(manager.loginWithPassword("fixture@example.com", "FixtureOnly1!"));
        const auto writes = [&] {
            int count = 0;
            for (const auto &request : authority.requests)
                if (request.contains("containerDrive")) ++count;
            return count;
        };
        QTRY_COMPARE_WITH_TIMEOUT(writes(), 1, 5000);
        QVERIFY(authority.profile.value("societyContainerDrive").isNull());
        QVERIFY(!manager.refreshContainerDrive());
        QCOMPARE(writes(), 1);

        // Model a lost response after the authority has committed the same
        // first write. A later verified read must retain it without writing a
        // second time, even though the client did not receive the response.
        QJsonObject accepted;
        if (alreadyCommitted) {
            accepted = {{"hostDeviceId", QString(64, 'a')}, {"imagePath", directory.path()},
                {"containerId", identifier}, {"revision", QUuid::createUuid().toString(QUuid::WithoutBraces)}};
            authority.profile.insert("societyContainerDrive", accepted);
        }
        QSignalSpy laterReads(&manager, &iisacc::accounts::AccountManager::containerDriveSynchronized);
        authority.hang = false;
        if (signOut) {
            QVERIFY(manager.logout());
            QTRY_VERIFY_WITH_TIMEOUT(!manager.isLoading(), 5000);
            QVERIFY(!manager.isAuthenticated());
            QVERIFY(manager.loginWithPassword("fixture@example.com", "FixtureOnly1!"));
        } else {
            QVERIFY(manager.refresh());
        }
        QTRY_VERIFY_WITH_TIMEOUT(!manager.isLoading() && manager.isAuthenticated(), 5000);
        // The identity transition can already have scheduled a read. Retry only
        // when no request is currently owned by the account manager.
        if (!signOut) QVERIFY(manager.refreshContainerDrive());
        QTRY_VERIFY_WITH_TIMEOUT(!laterReads.isEmpty(), 5000);
        if (alreadyCommitted) {
            QCOMPARE(writes(), 1);
            QCOMPARE(authority.profile.value("societyContainerDrive").toObject(), accepted);
        } else {
            QTRY_COMPARE_WITH_TIMEOUT(writes(), 2, 5000);
        }
        QTRY_COMPARE_WITH_TIMEOUT(authority.profile.value("societyContainerDrive").toObject().value("hostDeviceId").toString(), QString(64, 'a'), 5000);
        const auto registered = authority.profile.value("societyContainerDrive").toObject();
        QCOMPARE(registered.value("imagePath").toString(), directory.path());
        QCOMPARE(registered.value("containerId").toString(), identifier);
        QVERIFY(iiSocietyContainer::SocietyDrive::open(directory.path()));
    }
};

QTEST_GUILESS_MAIN(AccountDriveRegistrationTests)
#include "tst_accountdriveregistration.moc"
