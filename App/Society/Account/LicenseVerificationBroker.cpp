// SOC-4: broker side of asynchronous license re-verification (local-license-v2 extensions).
#include "AccountController.h"
#include "LicenseVerification.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QNetworkReply>
#include <QPointer>
#include <QRegularExpression>
#include <cmath>

using namespace society::license;

namespace {
void sendFrame(QLocalSocket *socket, const QJsonObject &value, bool close) {
    if (!socket || socket->state() != QLocalSocket::ConnectedState) return;
    const auto body = QJsonDocument(value).toJson(QJsonDocument::Compact);
    if (body.size() > 65536) return;
    const auto n = quint32(body.size());
    QByteArray header;
    header.append(char(n >> 24)); header.append(char(n >> 16)); header.append(char(n >> 8)); header.append(char(n));
    socket->setProperty("responded", true);
    socket->write(header + body);
    if (close) socket->disconnectFromServer();
}
const QHash<QString, QString> &verificationApps() {
    static const QHash<QString, QString> apps{{"congregation", "com.iisacc.congregation.painter"}, {"dreamscapes", "com.iisacc.dreamscapes"}};
    return apps;
}
constexpr int MaxLicenseSubscribers = 8;
}

void AccountController::setLicenseVerificationDirectory(const QString &directory) { licenseVerificationDirectory_ = directory; }
void AccountController::setLicenseVerificationKeys(const QHash<QString, QByteArray> &keys) { licenseVerificationKeys_ = keys; }

LicenseVerifier *AccountController::licenseVerifier(const QString &product) {
    if (!verificationApps().contains(product)) return nullptr;
    if (auto existing = licenseVerifiers_.value(product)) return existing;
    const auto path = licenseVerificationDirectory_.isEmpty() ? QString{} : licenseVerificationDirectory_ + "/" + product + ".json";
    if (!licenseVerificationDirectory_.isEmpty()) {
        QDir().mkpath(licenseVerificationDirectory_);
        QFile::setPermissions(licenseVerificationDirectory_, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    }
    const QPointer<AccountController> self(this);
    Transport transport = [self](const QByteArray &body, std::function<void(HttpResult)> done) {
        if (!self) { done({0, {}, -1}); return; }
        self->withBrokerAccount(self, [body, done](AccountController *account) {
            if (!account) return;   // unknown (restore pending/failed): keep state, grace keeps running
    if (!account->signedIn()) { done({401, {}, -1}); return; }
            auto *manager = account->manager();
            auto *reply = manager->postAuthenticated(manager->serviceUrl().resolved(QUrl(QString::fromLatin1(VerifyPath))), body);
            if (!reply) { done({0, {}, -1}); return; }
            reply->setReadBufferSize(16385);
            QObject::connect(reply, &QIODevice::readyRead, reply, [reply] { if (reply->bytesAvailable() > 16384) reply->abort(); });
            QObject::connect(reply, &QNetworkReply::finished, reply, [reply, done] {
                reply->deleteLater();
                HttpResult result;
                result.status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                result.body = reply->readAll();
                bool ok = false;
                const int retry = reply->rawHeader("Retry-After").trimmed().toInt(&ok);
                result.retryAfterSeconds = ok && retry >= 0 ? retry : -1;
                const auto type = reply->header(QNetworkRequest::ContentTypeHeader).toString().split(';').first().trimmed();
                if (result.status == 200 && type != "application/json") result.status = -1; // treated as transport failure
                done(result);
            });
        });
    };
    auto context = [self]() -> std::optional<VerifierContext> {
        if (!self) return std::nullopt;
        AccountController *account = self->brokerAccountFactory_ ? self->brokerAccount_.data() : self.data();
        if (!account || !account->signedIn() || (self->brokerAccountFactory_ && !self->brokerAccountIsCurrent(account))) return std::nullopt;
        const auto device = account->manager()->deviceInfo();
        const auto binding = account->manager()->sessionBinding();
        VerifierContext c;
        c.deviceId = device.value("id").toString();
        c.deviceType = device.value("type").toString();
        c.appId = device.value("appId").toString().isEmpty() ? QStringLiteral("com.iisacc.society") : device.value("appId").toString();
        c.deviceName = device.value("name").toString();
        c.devicePlatform = device.value("platform").toString();
        c.deviceOsVersion = device.value("osVersion").toString();
        c.deviceAppVersion = device.value("appVersion").toString();
        c.sessionId = binding.value("sessionId").toString();
        const auto expires = QDateTime::fromString(account->manager()->loginSession().value("expiresAt").toString(), Qt::ISODate);
        c.sessionExpiresAt = expires.isValid() ? expires.toSecsSinceEpoch() : 0;
        if (c.deviceId.isEmpty() || c.sessionId.isEmpty()) return std::nullopt;
        return c;
    };
    auto *verifier = new LicenseVerifier(product, path, std::move(transport), std::move(context),
        licenseVerificationKeys_.isEmpty() ? defaultTrustedKeys() : licenseVerificationKeys_, nullptr, this);
    licenseVerifiers_.insert(product, verifier);
    connect(verifier, &LicenseVerifier::statusChanged, this, [this, product] { publishLicenseStatus(product); });
    return verifier;
}

QJsonObject AccountController::licenseStatusJson(const QString &product) const {
    const auto verifier = licenseVerifiers_.value(product);
    return verifier ? verifier->status().toJson() : QJsonObject{};
}

void AccountController::startPersistedLicenseVerifiers() {
    if (licenseVerificationDirectory_.isEmpty()) return;
    for (auto it = verificationApps().cbegin(); it != verificationApps().cend(); ++it)
        if (QFile::exists(licenseVerificationDirectory_ + "/" + it.key() + ".json"))
            if (auto *v = licenseVerifier(it.key())) v->start(true);
}

void AccountController::syncLicenseVerifiers(AccountController *account) {
    // Logout clears verification state; a changed session resumes paused verifiers.
    if (!account) return;   // unknown (restore pending/failed): keep state, grace keeps running
    if (!account->signedIn()) {
        licenseVerificationBinding_.clear();
        for (const auto &v : std::as_const(licenseVerifiers_)) if (v) v->clear();
        return;
    }
    const auto binding = account->manager()->sessionBinding();
    const auto key = (binding.value("subject").toString() + '\n' + binding.value("deviceId").toString() + '\n'
                      + binding.value("sessionId").toString()).toUtf8();
    if (key == licenseVerificationBinding_) return;
    const bool subjectChanged = !licenseVerificationBinding_.isEmpty()
        && licenseVerificationBinding_.split('\n').value(0) != binding.value("subject").toString().toUtf8();
    licenseVerificationBinding_ = key;
    for (const auto &v : std::as_const(licenseVerifiers_)) {
        if (!v) continue;
        if (subjectChanged) v->clear();
        v->sessionChanged();
    }
}

void AccountController::publishLicenseStatus(const QString &product) {
    const auto verifier = licenseVerifiers_.value(product);
    if (!verifier) return;
    for (const auto &subscriber : std::as_const(licenseSubscribers_)) {
        if (!subscriber.socket || subscriber.product != product) continue;
        const bool pending=verifier->pending() || verifier->trialSyncPending();
        QJsonObject frame{{"requestId", subscriber.requestId}, {"code", pending ? "verification_pending" : "license_status"},
                          {"status", verifier->status().toJson()}};
        if (!pending) frame.insert("localToken", QString::fromLatin1(verifier->localToken()));
        sendFrame(subscriber.socket, frame, false);
    }
}

void AccountController::handleLicenseVerification(QLocalSocket *socket, const QJsonObject &input) {
    const auto product = input.value("productId").toString();
    const auto requestId = input.value("requestId").toString();
    const auto operation = input.value("operation").toString();
    const auto edition = input.value("edition").toString();
    const auto appVersion = input.value("appVersion").toString();
    const bool accountTrial=input.value("accountTrial").toBool(false);
    std::optional<TrialEvidence> trialEvidence;
    if (input.contains("accountTrial") && !input.value("accountTrial").isBool()) {
        sendFrame(socket, {{"code", "invalid_app_request"}, {"requestId", requestId}}, true); return;
    }
    if (input.contains("trialEvidence")) {
        const auto value=input.value("trialEvidence");const auto object=value.toObject();
        const auto expiry=object.value("expiresAt").toDouble(-1);
        const auto subject=object.value("subject").toString();
        static const QRegularExpression subjectRe("\\A[A-Za-z0-9_-]{1,128}\\z");
        if (!accountTrial || product!="dreamscapes" || !value.isObject() || object.size()!=3 ||
            !object.value("expiresAt").isDouble() || expiry<=30*86400 || expiry>9007199254740991.0 ||
            std::floor(expiry)!=expiry || !object.value("closed").isBool() || !object.value("subject").isString() ||
            (!subject.isEmpty() && !subjectRe.match(subject).hasMatch())) {
            sendFrame(socket, {{"code", "invalid_app_request"}, {"requestId", requestId}}, true); return;
        }
        trialEvidence=TrialEvidence{qint64(expiry),object.value("closed").toBool(),subject};
    }
    if (accountTrial && product!="dreamscapes") {
        sendFrame(socket, {{"code", "invalid_app_request"}, {"requestId", requestId}}, true); return;
    }
    const bool hasClientInfo = input.contains("edition") || input.contains("appVersion");
    if (hasClientInfo && ((edition != "store" && edition != "direct") || !validAppVersion(appVersion)
                          || (edition == "store" && currentPlatform() != "windows"))) {
        sendFrame(socket, {{"code", "invalid_app_request"}, {"requestId", requestId}}, true);
        return;
    }
    if (operation == "license-subscribe") {
        int active = 0;
        for (const auto &s : std::as_const(licenseSubscribers_)) if (s.socket) ++active;
        if (active >= MaxLicenseSubscribers) { sendFrame(socket, {{"code", "too_many_subscribers"}, {"requestId", requestId}}, true); return; }
        socket->setProperty("subscriber", true);   // exempt from the 10 s request timeout
    }
    withBrokerAccount(socket, [broker = QPointer<AccountController>(this), socket = QPointer<QLocalSocket>(socket), input,
                               product, requestId, operation, edition, appVersion, hasClientInfo, accountTrial, trialEvidence](AccountController *account) {
        if (!socket || !broker) return;
        if (!account || !account->signedIn()
            || input.value("deviceId").toString() != account->manager()->deviceInfo().value("id").toString()) {
            sendFrame(socket, {{"code", "society_account_required"}, {"requestId", requestId}}, true);
            return;
        }
        broker->syncLicenseVerifiers(account);
        auto *verifier = broker->licenseVerifier(product);
        if (!verifier) { sendFrame(socket, {{"code", "invalid_app_request"}, {"requestId", requestId}}, true); return; }
        verifier->start(true);
        const auto subject=account->manager()->sessionBinding().value("subject").toString();
        auto evidence=trialEvidence;
        if (evidence && !evidence->subject.isEmpty() && evidence->subject!=subject) evidence.reset();
        verifier->setAccountTrial(accountTrial,std::move(evidence),subject);
        if (hasClientInfo) verifier->setClientInfo(edition, appVersion);
        QJsonObject response{{"requestId", requestId}};
        if (operation == "license-reverify") {
            const int wait = verifier->reverify();
            response.insert("code", wait > 0 ? "rate_limited" : "reverify_started");
            if (wait > 0) response.insert("retryAfter", wait);
        } else if (verifier->pending() || verifier->trialSyncPending()) {
            response.insert("code", "verification_pending");
        } else {
            response.insert("code", operation == "license-subscribe" ? "license_status" : "local_token");
            // The raw server JWS: the app verifies it and makes the license decision itself.
            response.insert("localToken", QString::fromLatin1(verifier->localToken()));
        }
        response.insert("status", verifier->status().toJson());
        if (operation == "local-license-v2") {
            // Legacy account token for the SDK's signed-in/subject check, when already available.
            const auto token = account->manager()->licenseManager()->authorizationToken();
            if (!token.isEmpty()) response.insert("accountToken", QString::fromLatin1(token));
        }
        if (operation == "license-subscribe") {
            broker->licenseSubscribers_.removeIf([](const LicenseSubscriber &s) { return !s.socket; });
            broker->licenseSubscribers_.append({socket, product, requestId});
            sendFrame(socket, response, false);
        } else {
            sendFrame(socket, response, true);
        }
    });
}
