#include "Society/Updates/SocietyAccountUpdateFeed.h"
#include "Society/Updates/SocietyUpdateController.h"
#include "AccountServer.h"
#include <iiAccountManager>
#include <QJsonDocument>
#include <QNetworkProxy>
#include <QtTest>

/// Loopback fixture for the actual account adapter; no public service is used.
class SocietyUpdateFeedTest final : public QObject {
    Q_OBJECT
private slots:
    void authenticatedSessionSuppliesOnlySocietyUpdateInputs() {
        QNetworkProxy::setApplicationProxy(QNetworkProxy::NoProxy);
        AccountServer server; QVERIFY(server.server.listen(QHostAddress::LocalHost));
        iisacc::accounts::AccountManager account(server.url());
        auto device = account.deviceInfo();
        device["id"] = QString(64, 'a'); device["appId"] = "com.iisacc.society";
        device["name"] = "Update fixture"; device["type"] = "pc"; device["appVersion"] = "0.1.0";
        QVERIFY(account.setDeviceInfo(device));
        SocietyAccountUpdateFeed feed(&account);
        bool finished = false; std::optional<std::string> value;
        feed.check("society", "macos-arm64", "0.1.0", [&](auto body, auto) { value = std::move(body); finished = true; });
        QVERIFY(finished); QVERIFY(!value); QVERIFY(server.updateRequests.isEmpty());
        QVERIFY(account.loginWithPassword("builder@example.com", "FixtureOnly1!"));
        QTRY_VERIFY(account.isAuthenticated());
        server.updateResponse = [](const QJsonObject &input) {
            return QJsonObject{{"status", "available"}, {"productId", input.value("productId")},
                               {"platformKey", input.value("platformKey")}, {"version", "0.2.0"}};
        };
        finished = false;
        feed.check("society", "macos-arm64", "0.1.0", [&](auto body, auto) { value = std::move(body); finished = true; });
        QTRY_VERIFY(finished); QVERIFY(value);
        QCOMPARE(server.updateRequests.size(), 1);
        const auto request = server.updateRequests.first();
        QCOMPARE(request.value("productId").toString(), QString("society"));
        QCOMPARE(request.value("deviceId").toString(), QString(64, 'a'));
        QCOMPARE(request.value("currentVersion").toString(), QString("0.1.0"));
        QCOMPARE(request.value("action").toString(), QString("check"));
        QCOMPARE(request.value("releaseChannel").toString(), QString("application"));
        QVERIFY(!request.contains("password")); QVERIFY(!request.contains("token"));
        QCOMPARE(QJsonDocument::fromJson(QByteArray::fromStdString(*value)).object().value("version").toString(), QString("0.2.0"));
        {
            ii::runtime::EventLoop loop;
            SocietyUpdateController model(loop, feed, nullptr, QStringLiteral("0.1.0"));
            QVERIFY(model.execute(SocietyUpdateController::Command::Check));
            QTRY_VERIFY(model.available());
            QCOMPARE(model.latestVersion(), QStringLiteral("0.2.0"));
            QCOMPARE(server.updateRequests.size(), 2);
        }
        finished = false;
        feed.grantApplicationDelta("society", "macos-arm64", "0.2.0", "0.1.0",
            "ec027e9f-5625-441f-9cf8-77cbac492dcb", [&](auto body, auto) { value = std::move(body); finished = true; });
        QTRY_VERIFY(finished); QVERIFY(value);
        QCOMPARE(server.updateRequests.size(), 3);
        QCOMPARE(server.updateRequests.last().value("deltaFrom").toString(), QString("0.1.0"));
        QCOMPARE(server.updateRequests.last().value("deltaFormat").toString(), QString("iiapp1"));
        QCOMPARE(server.updateRequests.last().value("releaseChannel").toString(), QString("application"));
        server.updateHang = true; finished = false;
        feed.grant("society", "macos-arm64", "0.2.0", "ec027e9f-5625-441f-9cf8-77cbac492dcb",
                   [&](auto, auto) { finished = true; });
        QTRY_COMPARE(server.updateRequests.size(), 4);
        QCOMPARE(server.updateRequests.last().value("action").toString(), QString("grant"));
        QVERIFY(!server.updateRequests.last().contains("releaseChannel"));
        feed.cancel(); QTest::qWait(30); QVERIFY(!finished);
        server.updateHang = false; finished = false;
        const auto beforeDreamscapes = server.updateRequests.size();
        feed.check("dreamscapes", "macos-arm64", "0.1.1", [&](auto body, auto) { value = std::move(body); finished = true; });
        QVERIFY(finished); QVERIFY(!value); QCOMPARE(server.updateRequests.size(), beforeDreamscapes);
        finished = false;
        feed.check("congregation", "macos-arm64", "0.1.1", [&](auto body, auto) { value = std::move(body); finished = true; });
        QTRY_VERIFY(finished); QVERIFY(value);
        QCOMPARE(server.updateRequests.last().value("productId").toString(), QString("congregation"));
        QCOMPARE(server.updateRequests.last().value("currentVersion").toString(), QString("0.1.1"));
        const auto count = server.updateRequests.size();
        finished = false;
        feed.check("unknown-product", "macos-arm64", "0.1.1", [&](auto body, auto) { value = std::move(body); finished = true; });
        QVERIFY(finished); QVERIFY(!value); QCOMPARE(server.updateRequests.size(), count);
    }
};
QTEST_GUILESS_MAIN(SocietyUpdateFeedTest)
#include "tst_societyupdate_feed.moc"
