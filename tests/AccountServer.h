#pragma once
#include <tuple>
#include "PairingCredentialsFixture.h"
#include "LicenseTokenFixture.h"
#include <QCryptographicHash>
#include <QFile>
#include <QUuid>
#include <QJsonDocument>
#include <QJsonArray>
#include <QTcpServer>
#include <QTcpSocket>
#include <functional>

class AccountServer : public QObject {
public:
    QTcpServer server;
    QList<QJsonObject> requests;
    QList<QByteArray> headers;
    int status = 200;
    int pairingStatus = 0;
    int pairingVersion = 2;
    QDateTime pairingIssuedAt;
    bool hang = false;
    QString relayPath;
    quint16 relayPort = 0;
    bool distinctDeviceCookies = false;
    QByteArray avatarData;
    QJsonObject profile;
    std::function<QJsonObject(const QJsonObject&)> cloudFiles;
    QList<QJsonObject> cloudRequests;
    QList<QJsonObject> updateRequests;
    // SOC-4 fake license verification endpoint: returns {status, body, retryAfter}.
    std::function<std::tuple<int, QByteArray, int>(const QJsonObject&)> licenseVerify;
    QList<QJsonObject> verifyRequests;
    std::function<QJsonObject(const QJsonObject&)> updateResponse;
    bool updateHang = false;
    QList<QJsonObject> sessionRequests() const {
        QList<QJsonObject> result;
        for (const auto& request : requests) if (request.value("intent") != "container") result.append(request);
        return result;
    }
    QList<QByteArray> sessionHeaders() const {
        QList<QByteArray> result;
        for (qsizetype i = 0; i < requests.size(); ++i)
            if (requests[i].value("intent") != "container") result.append(headers[i]);
        return result;
    }
    AccountServer() {
        QFile fixture(SOCIETY_ACCOUNT_FIXTURE);
        if (fixture.open(QIODevice::ReadOnly)) profile = QJsonDocument::fromJson(fixture.readAll()).object().value("account").toObject();
        profile.insert("societyContainerDrive", QJsonValue::Null);
        connect(&server, &QTcpServer::newConnection, this, [this] {
            while (auto *socket = server.nextPendingConnection()) {
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
                connect(socket, &QTcpSocket::readyRead, this, [this, socket] {
                    if (socket->property("handled").toBool()) return;
                    const auto bytes = socket->property("bytes").toByteArray() + socket->readAll();
                    socket->setProperty("bytes", bytes);
                    const auto offset = bytes.indexOf("\r\n\r\n");
                    if (offset < 0) return;
                    int length = 0;
                    for (const auto &line : bytes.left(offset).split('\n'))
                        if (line.toLower().startsWith("content-length:")) length = line.mid(15).trimmed().toInt();
                    if (bytes.size() < offset + 4 + length) return;
                    socket->setProperty("handled", true);
                    if (relayPort && bytes.startsWith("GET " + relayPath.toUtf8() + " ")) {
                        // The fixture exposes the relay on the same account
                        // origin, just as the production reverse proxy does.
                        auto *upstream = new QTcpSocket(socket);
                        connect(upstream, &QTcpSocket::connected, upstream, [upstream, bytes] { upstream->write(bytes); });
                        connect(upstream, &QTcpSocket::readyRead, socket, [upstream, socket] { socket->write(upstream->readAll()); });
                        connect(socket, &QTcpSocket::readyRead, upstream, [socket, upstream] { upstream->write(socket->readAll()); });
                        connect(upstream, &QTcpSocket::disconnected, socket, &QTcpSocket::disconnectFromHost);
                        upstream->connectToHost(QHostAddress::LocalHost, relayPort);
                        return;
                    }
                    if (bytes.startsWith("GET /media/avatars/") && !avatarData.isEmpty()) {
                        socket->write("HTTP/1.1 200 OK\r\nContent-Type: image/png\r\nConnection: close\r\nContent-Length: "
                            + QByteArray::number(avatarData.size()) + "\r\n\r\n" + avatarData);
                        socket->disconnectFromHost();
                        return;
                    }
                    const auto wire = QJsonDocument::fromJson(bytes.mid(offset + 4, length)).object();
                    if (bytes.startsWith("POST /api/account/license/verify ") && licenseVerify) {
                        verifyRequests.append(wire);
                        const auto [status, body, retryAfter] = licenseVerify(wire);
                        socket->write("HTTP/1.1 " + QByteArray::number(status) + " Response\r\nContent-Type: application/json\r\nConnection: close\r\n"
                            + (retryAfter > 0 ? "Retry-After: " + QByteArray::number(retryAfter) + "\r\n" : QByteArray())
                            + "Content-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
                        socket->disconnectFromHost();return;
                    }
                    if(bytes.startsWith("POST /Account/GraphQL ") && wire.value("query").toString().contains("accountUpdates(input: $input)")) {
                        const auto input=wire.value("variables").toObject().value("input").toObject();updateRequests.append(input);
                        if (updateHang) return;
                        const QJsonObject payload = updateResponse ? updateResponse(input)
                            : QJsonObject{{"status","release_unavailable"},{"productId",input.value("productId")},{"platformKey",input.value("platformKey")}};
                        const auto body=QJsonDocument(QJsonObject{{"data",QJsonObject{{"accountUpdates",payload}}}}).toJson(QJsonDocument::Compact);
                        socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: "+QByteArray::number(body.size())+"\r\n\r\n"+body);
                        socket->disconnectFromHost();return;
                    }
                    if (bytes.startsWith("POST /Account/GraphQL ") && wire.value("query").toString().contains("societyFiles(input: $input)")) {
                        const auto input = wire.value("variables").toObject().value("input").toObject();
                        cloudRequests.append(input);
                        const auto payload = cloudFiles ? cloudFiles(input) : QJsonObject{};
                        const auto body = QJsonDocument(QJsonObject{{"data", QJsonObject{{"societyFiles", payload}}}}).toJson(QJsonDocument::Compact);
                        socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
                        socket->disconnectFromHost(); return;
                    }
                    if (bytes.startsWith("POST /Account/GraphQL ") && wire.value("query").toString().contains("accountSession {")) {
                        const auto account = status == 200 && bytes.contains("iisacc_auth_id=fixture-id") ? QJsonValue(profile) : QJsonValue(QJsonValue::Null);
                        const auto body = QJsonDocument(QJsonObject{{"data", QJsonObject{{"accountSession", QJsonObject{{"account", account}}}}}}).toJson();
                        socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
                        socket->disconnectFromHost(); return;
                    }
                    if(bytes.startsWith("POST /Account/GraphQL ")&&wire.value("query").toString().contains("accountConnections(input: $input)")) {
                        const auto input=wire.value("variables").toObject().value("input").toObject();QJsonObject payload;
                        if(input.value("operation")=="revoke") {revokedSession=input.value("sessionId").toString();payload={{"revoked",1},{"currentRevoked",false}};}
                        else {
                            QJsonArray sessions{QJsonObject{{"id",QString(32,'a')},{"current",true},{"client","app"},
                                {"device",QJsonObject{{"name","Society Mac"},{"appId","com.iisacc.society"}}},{"expiresAt","2100-01-01T00:00:00Z"}}};
                            if(revokedSession.isEmpty())sessions.append(QJsonObject{{"id",QString(32,'b')},{"current",false},{"client","app"},
                                {"device",QJsonObject{{"name","Fixture iPad"},{"appId","com.iisacc.congregation.painter"}}},{"expiresAt","2100-01-01T00:00:00Z"}});
                            sessions.append(QJsonObject{{"id",QString(32,'c')},{"current",false},{"client","app"},
                                {"device",QJsonObject{{"name","Old Vincent"},{"appId","com.iisacc.vincent"}}},{"expiresAt","2100-01-01T00:00:00Z"}});
                            payload={{"subject",profile.value("sub")},{"sessions",sessions}};
                        }
                        const auto body=QJsonDocument(QJsonObject{{"data",QJsonObject{{"accountConnections",payload}}}}).toJson(QJsonDocument::Compact);
                        socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: "+QByteArray::number(body.size())+"\r\n\r\n"+body);
                        socket->disconnectFromHost();return;
                    }
                    if(bytes.startsWith("POST /Account/GraphQL ")&&wire.value("query").toString().contains("accountLicenses(input: $input)")) {
                        ++licenseRequests;if(licenseHang)return;const auto input=wire.value("variables").toObject().value("input").toObject();
                        const auto checked=QDateTime::currentSecsSinceEpoch();QJsonArray rows;
                        for(const auto& product:input.value("products").toArray()) rows.append(QJsonObject{{"productId",product},{"licensed",licenseOwned},
                            {"subject",profile.value("sub")},{"checkedAt",checked},{"expiresAt",QJsonValue::Null},{"manager","society"}});
                        QJsonArray claims;for(const auto&r:rows){auto o=r.toObject();claims.append(QJsonObject{{"productId",o.value("productId")},{"licensed",o.value("licensed")},{"expiresAt",QJsonValue::Null}});}
                        const QJsonObject payload{{"v",1},{"iss","https://iisacc.com"},{"aud","society"},{"sub",licenseForeign?QJsonValue("foreign"):profile.value("sub")},
                            {"deviceId",input.value("deviceId")},{"issuedAt",checked},{"expiresAt",checked+86400},{"licenses",claims}};
                        const auto token=license_fixture::sign(QJsonDocument(payload).toJson(QJsonDocument::Compact).toStdString());
                        const auto body=QJsonDocument(QJsonObject{{"data",QJsonObject{{"accountLicenses",QJsonObject{{"subject",profile.value("sub")},
                            {"licenses",rows},{"checkedAt",checked},{"licenseToken",QString::fromStdString(token)}}}}}}).toJson(QJsonDocument::Compact);
                        socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: "+QByteArray::number(body.size())+"\r\n\r\n"+body);
                        socket->disconnectFromHost();return;
                    }
                    if (!bytes.startsWith("POST /Account/GraphQL ") || !wire.value("query").toString().contains("appSession(input: $input)")) {
                        socket->write("HTTP/1.1 400 Bad Request\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
                        socket->disconnectFromHost(); return;
                    }
                    const auto input = wire.value("variables").toObject().value("input").toObject();
                    requests.append(input); headers.append(bytes.left(offset));
                    if (hang) return;
                    const auto intent = input.value("intent").toString();
                    const int responseStatus = intent == "pairing" && pairingStatus ? pairingStatus : status;
                    QJsonObject payload{{"account", QJsonValue::Null}, {"session", QJsonValue::Null}};
                    QByteArray cookies;
                    if (responseStatus != 200) payload.insert("error", QJsonObject{{"code", responseStatus == 401 ? "invalid_credentials" : "unavailable"}});
                    else if (intent != "logout") {
                        payload.insert("account", profile);
                        payload.insert("session", QJsonObject{{"id", QString(32, 'a')}, {"client", "app"}, {"current", true},
                            {"device", input.value("device")}, {"createdAt", "2026-09-09T00:00:00Z"},
                            {"lastSeenAt", "2026-09-09T00:00:00Z"}, {"expiresAt", "2100-01-01T00:00:00Z"}});
                        const auto identity = distinctDeviceCookies ? "fixture-" + input.value("device").toObject().value("id").toString().toUtf8() : QByteArray("fixture-id");
                        cookies = "Set-Cookie: iisacc_auth_id=" + identity + "; Path=/; HttpOnly\r\n"
                                  "Set-Cookie: iisacc_auth_refresh=fixture-refresh; Path=/; HttpOnly; Max-Age=3600\r\n"
                                  "Set-Cookie: iisacc_login_session=fixture-session; Path=/; HttpOnly; Max-Age=3600\r\n";
                        if (intent == "container") {
                            if (input.contains("containerDrive")) {
                                auto location = input.value("containerDrive").toObject();
                                location.remove("expectedRevision");
                                location.insert("hostDeviceId", input.value("device").toObject().value("id"));
                                location.insert("revision", QUuid::createUuid().toString(QUuid::WithoutBraces));
                                profile.insert("societyContainerDrive", location);
                            }
                            payload = {{"societyContainerDrive", profile.value("societyContainerDrive").isUndefined()
                                ? QJsonValue(QJsonValue::Null) : profile.value("societyContainerDrive")}};
                            cookies.clear();
                        }
                        if (intent == "pairing") {
                            auto proof = pairingVersion == 2 ? localPairingCredentialsFixture(scope(), 'a',
                                pairingIssuedAt.isValid() ? pairingIssuedAt : QDateTime::currentDateTimeUtc())
                                : pairingCredentialsFixture(scope());
                            if (pairingVersion == 1)
                                proof.insert("refreshAt", QDateTime::currentDateTimeUtc().addSecs(200).toString(Qt::ISODate));
                            proof.insert("deviceId", input.value("device").toObject().value("id"));
                            proof.insert("sessionId", QString(32, 'a'));
                            if (!relayPath.isEmpty()) proof.insert("relayEndpoint", relayPath);
                            payload = {{"pairing", proof}}; cookies.clear();
                        }
                    }
                    const auto envelope = responseStatus == 200 ? QJsonObject{{"data", QJsonObject{{"appSession", payload}}}}
                        : QJsonObject{{"errors", QJsonArray{QJsonObject{{"message", "Rejected"}, {"extensions", QJsonObject{{"status", responseStatus}, {"result", payload}}}}}}};
                    const auto body = QJsonDocument(envelope).toJson(QJsonDocument::Compact);
                    socket->write("HTTP/1.1 " + QByteArray::number(200) + " Response\r\nContent-Type: application/json\r\n"
                        "Connection: close\r\n" + cookies + "Content-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
                    socket->disconnectFromHost();
                });
            }
        });
    }
    QString revokedSession;
    bool licenseOwned=true,licenseHang=false,licenseForeign=false;
    int licenseRequests=0;
    QUrl url() const { return QUrl(QString("http://127.0.0.1:%1").arg(server.serverPort())); }
    QString scope() const {
        return QString::fromLatin1(QCryptographicHash::hash("society-auto-pair-v1\n" + url().toEncoded() + '\n'
            + profile.value("sub").toString().toUtf8(), QCryptographicHash::Sha256).toHex());
    }
};
