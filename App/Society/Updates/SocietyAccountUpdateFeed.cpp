#include "SocietyAccountUpdateFeed.h"

#include <iiAccountManager>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUuid>

namespace {
constexpr qsizetype maxResponse = 65536;
}

SocietyAccountUpdateFeed::SocietyAccountUpdateFeed(iisacc::accounts::AccountManager *account, QObject *parent,
                                                   bool productDirectory)
    : QObject(parent), account_(account), productDirectory_(productDirectory) {}
SocietyAccountUpdateFeed::~SocietyAccountUpdateFeed() { cancel(); }

void SocietyAccountUpdateFeed::cancel() noexcept {
    completion_ = {}; body_.clear(); binding_.clear(); oversized_ = false;
    if (reply_) {
        auto *reply = reply_.data(); reply_ = nullptr;
        disconnect(reply, nullptr, this, nullptr); reply->abort(); reply->deleteLater();
    }
}

void SocietyAccountUpdateFeed::check(std::string product, std::string platform, std::string current, Completion done) {
    request(std::move(product), std::move(platform), "check", std::move(current), {}, {}, {}, std::move(done));
}
void SocietyAccountUpdateFeed::grant(std::string product, std::string platform, std::string version,
                                    std::string requestId, Completion done) {
    request(std::move(product), std::move(platform), "grant", std::move(version), {}, {}, std::move(requestId), std::move(done));
}
void SocietyAccountUpdateFeed::grantIncremental(std::string product, std::string platform, std::string version,
        std::string baseVersion, std::string requestId, Completion done) {
    request(std::move(product), std::move(platform), "grant", std::move(version), std::move(baseVersion),
            "iiudlt1", std::move(requestId), std::move(done));
}
void SocietyAccountUpdateFeed::grantApplicationDelta(std::string product, std::string platform, std::string version,
        std::string baseVersion, std::string requestId, Completion done) {
    request(std::move(product), std::move(platform), "grant", std::move(version), std::move(baseVersion),
            "iiapp1", std::move(requestId), std::move(done));
}
void SocietyAccountUpdateFeed::grantProductDirectoryDelta(std::string product, std::string platform, std::string version,
        std::string baseVersion, std::string requestId, Completion done) {
    if (!productDirectory_) { if (done) done({}, "Product directory channel unavailable"); return; }
    request(std::move(product), std::move(platform), "grant", std::move(version), std::move(baseVersion),
            "iibundle1", std::move(requestId), std::move(done));
}

void SocietyAccountUpdateFeed::request(std::string product, std::string platform, std::string action,
        std::string version, std::string baseVersion, std::string format, std::string requestId, Completion done) {
    // These are the product scopes accepted by the account update service.
    // The server still checks the session, device, entitlement and release.
    // Dreamscapes uses an explicitly selected, independently signed release
    // folder. Never fall back to an operator-funded account update grant.
    if (reply_ || (product != "society" && product != "congregation") || !account_) {
        if (done) done({}, "Society account update service unavailable");
        return;
    }
    if (!account_->isAuthenticated()) { if (done) done({}, "society-sign-in-required"); return; }
    const auto device = account_->deviceInfo().value("id").toString();
    if (device.size() != 64) { if (done) done({}, "Society device session unavailable"); return; }
    QJsonObject input{{"productId", QString::fromStdString(product)}, {"platformKey", QString::fromStdString(platform)},
                      {"deviceId", device}, {"action", QString::fromStdString(action)}};
    input.insert(action == "check" ? "currentVersion" : "version", QString::fromStdString(version));
    if (action == "grant") input.insert("requestId", QString::fromStdString(requestId));
    // Society manages application trees. A newer installer-only release must
    // never hide the compatible image channel during a check or delta grant.
    if (action == "check" || format == "iiapp1" || format == "iibundle1")
        input.insert("releaseChannel", productDirectory_ ? "bundle" : "application");
    if (!baseVersion.empty()) {
        input.insert("deltaFrom", QString::fromStdString(baseVersion)); input.insert("deltaFormat", QString::fromStdString(format));
    }
    const auto payload = QJsonDocument(QJsonObject{
        {"query", "mutation AccountUpdates($input: JSON!) { accountUpdates(input: $input) }"},
        {"variables", QJsonObject{{"input", input}}}}).toJson(QJsonDocument::Compact);
    binding_ = account_->sessionBinding();
    auto *reply = account_->postAuthenticated(account_->serviceUrl().resolved(QUrl("/Account/GraphQL")), payload);
    if (!reply) { binding_.clear(); if (done) done({}, "Society account update service unavailable"); return; }
    reply_ = reply; completion_ = std::move(done); body_.clear(); oversized_ = false;
    reply->setReadBufferSize(maxResponse + 1);
    connect(reply, &QIODevice::readyRead, this, [this, reply] {
        if (reply_ != reply) return;
        body_ += reply->readAll();
        if (body_.size() > maxResponse) { oversized_ = true; reply->abort(); }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        if (reply_ != reply) return;
        body_ += reply->readAll();
        const auto code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const auto contentType = reply->header(QNetworkRequest::ContentTypeHeader).toString().split(';').first().trimmed();
        const bool transportOkay = !oversized_ && body_.size() <= maxResponse &&
            reply->error() == QNetworkReply::NoError && code == 200 && contentType == "application/json" &&
            account_ && account_->matchesSessionBinding(binding_);
        QJsonParseError error;
        const auto root = QJsonDocument::fromJson(body_, &error).object();
        const auto result = root.value("data").toObject().value("accountUpdates");
        const bool okay = transportOkay && error.error == QJsonParseError::NoError &&
            !root.contains("errors") && result.isObject() && !result.toObject().isEmpty();
        auto done = std::move(completion_);
        const auto output = okay ? QJsonDocument(result.toObject()).toJson(QJsonDocument::Compact).toStdString() : std::string{};
        reply_ = nullptr; body_.clear(); binding_.clear(); oversized_ = false; reply->deleteLater();
        if (done) { if (okay) done(output, {}); else done({}, "Society account update service unavailable"); }
    });
}
