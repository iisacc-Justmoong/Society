#include "Society/Network/RemoteContainerAccess.h"

#include <QElapsedTimer>
#include <QJsonArray>
#include <QSignalSpy>
#include <QTest>
#include <QTimer>
#include <QUuid>

// Tests use only an in-memory transport and synthetic account/container IDs.
// The event loop belongs to this test; no live Society process is contacted.
class RemoteContainerAccessTests : public QObject {
    Q_OBJECT
private slots:
    // A host is allowed to keep its job pending for longer than 30 seconds.
    // Every poll must retain the same token and the eventual response must be
    // delivered once, even when the simulated round trips are slow.
    void pendingHostCanCompleteAfterThirtySeconds() {
        const auto container = QUuid::createUuid().toString(QUuid::WithoutBraces);
        QElapsedTimer elapsed; elapsed.start();
        RemoteContainerAccess *access = nullptr;
        QString firstToken;
        bool changedToken = false;
        int sends = 0;
        RemoteContainerAccess router([&](const QString &peer, const QJsonObject &envelope) {
            if (peer != QLatin1String("host")) return QString{};
            const auto currentToken = envelope.value("token").toString();
            if (firstToken.isEmpty()) firstToken = currentToken;
            else if (firstToken != currentToken) changedToken = true;
            const auto id = QString::number(++sends);
            const bool finished = elapsed.elapsed() >= 31000;
            const QJsonObject response = finished
                ? QJsonObject{{"ok", true}, {"result", QJsonObject{
                    {"ok", true}, {"container", container}, {"version", "directory-v1"},
                    {"entries", QJsonArray{}}}}}
                : QJsonObject{{"ok", true}, {"pending", true}};
            QTimer::singleShot(finished ? 0 : 1000, &router,
                [&, id, response] { access->receive(id, response, QStringLiteral("remote")); });
            return id;
        });
        access = &router;
        QSignalSpy replies(&router, &RemoteContainerAccess::completed);
        const auto request = router.request("host", {{"op", "list"}, {"path", "Models"}},
                                            "account-scope", container);
        QVERIFY(!request.isEmpty());
        QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 38000);
        QCOMPARE(replies.first()[0].toString(), request);
        const auto response = replies.first()[1].toJsonObject();
        QVERIFY2(response.value("ok").toBool(), qPrintable(response.value("error").toString()));
        QCOMPARE(replies.first()[2].toString(), QStringLiteral("remote"));
        QVERIFY(elapsed.elapsed() >= 31000);
        QVERIFY(sends > 1);
        QVERIFY(!firstToken.isEmpty());
        QVERIFY(!changedToken);
    }

    // Disconnect invalidates the logical request. A delayed reply from the
    // former transport must not complete it or a later request.
    void resetDiscardsLateResponses() {
        const auto container = QUuid::createUuid().toString(QUuid::WithoutBraces);
        int sends = 0;
        RemoteContainerAccess router([&](const QString &, const QJsonObject &) {
            return QString::number(++sends);
        });
        QSignalSpy replies(&router, &RemoteContainerAccess::completed);
        QVERIFY(!router.request("host", {{"op", "list"}, {"path", "Models"}},
                                "account-scope", container).isEmpty());
        QTRY_COMPARE(sends, 1);
        router.reset();
        const auto current = router.request("host", {{"op", "list"}, {"path", "Models"}},
                                            "account-scope", container);
        QVERIFY(!current.isEmpty());
        QTRY_COMPARE(sends, 2);
        const QJsonObject response{{"ok", true}, {"result", QJsonObject{
            {"ok", true}, {"container", container}, {"version", "directory-v1"},
            {"entries", QJsonArray{}}}}};
        router.receive(QStringLiteral("1"), response, QStringLiteral("remote"));
        QCOMPARE(replies.size(), 0);
        router.receive(QStringLiteral("2"), response, QStringLiteral("remote"));
        QCOMPARE(replies.size(), 1);
        QCOMPARE(replies.first()[0].toString(), current);
        QVERIFY(replies.first()[1].toJsonObject().value("ok").toBool());
    }

    // A silent host must still fail within the injected deadline. Its late
    // response cannot complete the request twice or poison the next request.
    void timeoutRetiresRequestAndAllowsAnother() {
        const auto container = QUuid::createUuid().toString(QUuid::WithoutBraces);
        RemoteContainerAccess *access = nullptr;
        int sends = 0;
        RemoteContainerAccess router([&](const QString &, const QJsonObject &) {
            const auto id = QString::number(++sends);
            if (sends == 2) {
                const QJsonObject response{{"ok", true}, {"result", QJsonObject{
                    {"ok", true}, {"container", container}, {"version", "directory-v1"},
                    {"entries", QJsonArray{}}}}};
                QTimer::singleShot(0, &router,
                    [&, id, response] { access->receive(id, response, QStringLiteral("remote")); });
            }
            return id;
        }, nullptr, 100);
        access = &router;
        QSignalSpy replies(&router, &RemoteContainerAccess::completed);
        const auto first = router.request("host", {{"op", "list"}, {"path", "Models"}},
                                          "account-scope", container);
        QVERIFY(!first.isEmpty());
        QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 1000);
        QCOMPARE(replies.first()[0].toString(), first);
        QCOMPARE(replies.first()[1].toJsonObject().value("error").toString(), QStringLiteral("host_request_timeout"));
        router.receive(QStringLiteral("1"), {{"ok", true}, {"pending", true}}, QStringLiteral("remote"));
        QCOMPARE(replies.size(), 1);
        const auto second = router.request("host", {{"op", "list"}, {"path", "Models"}},
                                           "account-scope", container);
        QVERIFY(!second.isEmpty());
        QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 2, 1000);
        QCOMPARE(replies.last()[0].toString(), second);
        QVERIFY(replies.last()[1].toJsonObject().value("ok").toBool());
        QTest::qWait(150);
        QCOMPARE(replies.size(), 2);
    }

    // An invalid deadline is rejected before any transport is invoked.
    void rejectsNonpositiveDeadline() {
        bool sent = false;
        RemoteContainerAccess router([&](const QString &, const QJsonObject &) {
            sent = true; return QStringLiteral("unexpected");
        }, nullptr, 0);
        QVERIFY(router.request("host", {{"op", "list"}, {"path", "Models"}}, "account-scope",
                               QUuid::createUuid().toString(QUuid::WithoutBraces)).isEmpty());
        QVERIFY(!sent);
    }
};

QTEST_GUILESS_MAIN(RemoteContainerAccessTests)
#include "tst_remotecontaineraccess.moc"
