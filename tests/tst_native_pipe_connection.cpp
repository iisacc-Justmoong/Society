#include "Society/Native/NativeBackendConnection.h"
#include "Society/Native/NativeFilesSession.h"
#include "Shared/LocalBackendAddress.h"
#include <QDir>
#include <QLocalServer>
#include <QLocalSocket>
#include <QTemporaryDir>
#include <QTest>
#include <memory>
#include <vector>

using namespace society::native;
using ii::core::Value;

class NativePipeConnectionTests final : public QObject {
    Q_OBJECT
private slots:
#if defined(SOCIETY_NATIVE_QT_LOCAL)
    // An unavailable backend may be started by an injected host, but frequent
    // connection retries must not start duplicate daemon processes.
    void missingServiceRequestsOneThrottledStart() {
        QTemporaryDir root(QDir::cleanPath(QStringLiteral(SOCIETY_TEST_DIRECTORY) + "/../start-XXXXXX"));
        QVERIFY(root.isValid());
        const auto address = societyBackendAddress(root.path());
        ii::runtime::EventLoop loop;
        NativeFilesViewModel model;
        NativeFilesSession session(loop, model, address.toUtf8().toStdString(), 25);
        int launches = 0;
        session.startBackend = [&] { ++launches; return true; };
        connectNativeFilesSession(session);
        QTRY_COMPARE_WITH_TIMEOUT(launches, 1, 3000);
        QTest::qWait(200);
        QCOMPARE(launches, 1);
        QLocalServer server;
        server.setSocketOptions(QLocalServer::UserAccessOption);
        QVERIFY2(server.listen(address), qPrintable(server.errorString()));
        QTRY_VERIFY_WITH_TIMEOUT(server.hasPendingConnections(), 5000);
        QCOMPARE(launches, 1);
    }
#endif

    // Storage can open before the background service is ready. Once that
    // service starts or restarts, the same view must receive its drive and
    // subscribe to device updates without another user action.
    void storageConnectsAfterDelayedServiceAndReconnectsAfterRestart() {
        QTemporaryDir root(QDir::cleanPath(QStringLiteral(SOCIETY_TEST_DIRECTORY) + "/../p-XXXXXX"));
        QVERIFY(root.isValid());
        const auto address = societyBackendAddress(root.path());
        ii::runtime::EventLoop loop;
        QTimer pump;
        QObject::connect(&pump, &QTimer::timeout, &pump, [&loop] { loop.poll(); });
        pump.start(2);
        NativeFilesViewModel model;
        model.networkEnabled = true;
        int notifications = 0;
        model.onNotificationChanged = [&] { ++notifications; };
        NativeFilesSession session(loop, model, address.toUtf8().toStdString(), 50);
        connectNativeFilesSession(session);
        QTRY_VERIFY_WITH_TIMEOUT(model.canReconnect.get(), 3000);
        QTest::qWait(200);
        QCOMPARE(notifications, 1); // Repeated attempts do not repeat the same error.

        const auto sendState = [](QLocalSocket &peer) {
            const auto frame = BackendFrames::encode(Value(Value::Object{
                {"type", Value("state")},
                {"state", Value(Value::Object{{"selectedContainer", Value("/fixture/Society")}})}}));
            return frame && peer.write(frame->data(), qint64(frame->size())) == qint64(frame->size()) && peer.flush();
        };
        const auto subscribed = [](QLocalSocket &peer, BackendFrames &decoder, std::vector<Value> &requests) {
            const auto bytes = peer.readAll();
            if (!bytes.isEmpty() && !decoder.feed(std::string_view(bytes.constData(), std::size_t(bytes.size())), requests)) return false;
            for (const auto &request : requests) {
                const auto op = request.find("op");
                if (op) if (const auto text = op->get().get<std::string>(); text && text->get() == "storageNetworkSubscribe") return true;
            }
            return false;
        };
        QLocalServer server; server.setSocketOptions(QLocalServer::UserAccessOption);
        QVERIFY2(server.listen(address), qPrintable(server.errorString()));
        QTRY_VERIFY_WITH_TIMEOUT(server.hasPendingConnections(), 5000);
        std::unique_ptr<QLocalSocket> peer(server.nextPendingConnection()); QVERIFY(peer);
        QVERIFY(sendState(*peer));
        QTRY_COMPARE(model.activeContainer.get(), std::string("/fixture/Society"));
        BackendFrames decoder; std::vector<Value> requests;
        QTRY_VERIFY(subscribed(*peer, decoder, requests));
        peer->disconnectFromServer(); server.close();
        QTRY_VERIFY_WITH_TIMEOUT(model.canReconnect.get(), 3000);
        QVERIFY2(server.listen(address), qPrintable(server.errorString()));
        QTRY_VERIFY_WITH_TIMEOUT(server.hasPendingConnections(), 5000);
        peer.reset(server.nextPendingConnection()); QVERIFY(peer);
        QVERIFY(sendState(*peer));
        QTRY_COMPARE(model.activeContainer.get(), std::string("/fixture/Society"));
        BackendFrames newDecoder; std::vector<Value> newRequests;
        QTRY_VERIFY(subscribed(*peer, newDecoder, newRequests));
    }

    // This exercises the Windows-selected Qt local transport with a real,
    // isolated local server. Windows additionally checks its native pipe SID.
    void verifiedPeerExchangesFramedMessagesAndCanReconnect() {
        // macOS Unix-domain socket paths are short; keep the isolated
        // fixture in resources/.state without the longer per-run directory.
        QTemporaryDir root(QDir::cleanPath(QStringLiteral(SOCIETY_TEST_DIRECTORY) + "/../p-XXXXXX")); QVERIFY(root.isValid());
        const auto address = societyBackendAddress(root.path());
        QLocalServer server; server.setSocketOptions(QLocalServer::UserAccessOption);
        QVERIFY2(server.listen(address), qPrintable(server.errorString()));
        ii::runtime::EventLoop loop;
        QTimer pump;
        QObject::connect(&pump, &QTimer::timeout, &pump, [&loop] { loop.poll(); });
        pump.start(2);
        NativeBackendConnection client(loop);
        std::vector<Value> messages;
        bool connected = false, disconnected = false; std::string error;
        client.onConnected = [&] { connected = true; };
        client.onDisconnected = [&] { disconnected = true; };
        client.onMessage = [&](Value message) { messages.push_back(std::move(message)); };
        client.onError = [&](std::string message) { error = std::move(message); };
        QVERIFY(client.connect(address.toUtf8().toStdString()).has_value());
        QTRY_VERIFY(connected && client.connected() && server.hasPendingConnections());
        std::unique_ptr<QLocalSocket> peer(server.nextPendingConnection()); QVERIFY(peer);
        const auto frame = BackendFrames::encode(Value(Value::Object{{"type", Value("state")}})); QVERIFY(frame);
        QCOMPARE(peer->write(frame->data(), 2), qint64(2)); peer->flush();
        QTest::qWait(20); QVERIFY(messages.empty());
        QCOMPARE(peer->write(frame->data() + 2, qint64(frame->size() - 2)), qint64(frame->size() - 2)); peer->flush();
        QTRY_COMPARE(messages.size(), std::size_t(1));
        QVERIFY(client.send(Value(Value::Object{{"op", Value("snapshot")}})));
        BackendFrames decode; std::vector<Value> requests;
        const auto receivedRequest = [&] {
            const auto bytes = peer->readAll();
            return (bytes.isEmpty() || decode.feed(std::string_view(bytes.constData(), std::size_t(bytes.size())), requests))
                && requests.size() == 1;
        };
        QTRY_VERIFY(receivedRequest());
        peer->disconnectFromServer();
        QTRY_VERIFY(disconnected && !client.connected());
        QVERIFY(error.empty());
        client.close(); connected = false;
        QVERIFY(client.connect(address.toUtf8().toStdString()).has_value());
        QTRY_VERIFY(connected && client.connected());
        client.close(); QVERIFY(!client.connected());
    }

    void untrustedPeerCannotSendOrReceive() {
        QTemporaryDir root(QDir::cleanPath(QStringLiteral(SOCIETY_TEST_DIRECTORY) + "/../p-XXXXXX")); QVERIFY(root.isValid());
        const auto address = societyBackendAddress(root.path());
        QLocalServer server; server.setSocketOptions(QLocalServer::UserAccessOption); QVERIFY(server.listen(address));
        ii::runtime::EventLoop loop;
        QTimer pump;
        QObject::connect(&pump, &QTimer::timeout, &pump, [&loop] { loop.poll(); });
        pump.start(2);
        NativeBackendConnection client(loop, [](const auto &) { return false; });
        bool denied = false;
        client.onError = [&](const std::string &) { denied = true; };
        QVERIFY(client.connect(address.toUtf8().toStdString()).has_value());
        QTRY_VERIFY(denied); QVERIFY(!client.connected());
        QVERIFY(!client.send(Value(Value::Object{{"op", Value("snapshot")}})));
    }
};

QTEST_GUILESS_MAIN(NativePipeConnectionTests)
#include "tst_native_pipe_connection.moc"
