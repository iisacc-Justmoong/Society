#include "LicenseVerification.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLoggingCategory>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QSysInfo>
#include <algorithm>
#include <openssl/evp.h>
#if defined(Q_OS_DARWIN)
#include <mach/mach_time.h>
#include <sys/sysctl.h>
#elif defined(Q_OS_LINUX) || defined(Q_OS_ANDROID)
#include <time.h>
#elif defined(Q_OS_WIN)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

Q_LOGGING_CATEGORY(lcLicenseVerify, "society.license.verify")

namespace society::license {
namespace {
constexpr qint64 Minute = 60'000, Hour = 60 * Minute, Day = 24 * Hour;
constexpr qint64 ClockSkewToleranceMs = 5 * Minute;
constexpr qint64 MaxValidityMs = 7 * Day;
constexpr qint64 MaxResponseBytes = 16384;
// Proposed contract (user decision 12-10 18:16/18:17): no version-locked state; an expired annual
// license restricts every edition alike. Unknown values are kept but treated as not_owned (restrictive).
const QSet<QString> Decisions{"licensed", "expired", "revoked", "not_owned", "platform_not_covered"};
const QSet<QString> ServerReasons{"none", "annual_expired", "major_not_covered", "revoked", "not_owned"};

qint64 parseTime(const QJsonValue &value) {
    if (value.isDouble()) {
        const auto n = qint64(value.toDouble());
        return n > 100'000'000'000LL ? n / 1000 : n;   // accept seconds or milliseconds
    }
    if (value.isString()) {
        const auto t = QDateTime::fromString(value.toString(), Qt::ISODateWithMs);
        if (t.isValid()) return t.toSecsSinceEpoch();
        const auto u = QDateTime::fromString(value.toString(), Qt::ISODate);
        if (u.isValid()) return u.toSecsSinceEpoch();
    }
    return 0;
}
bool ed25519Verify(const QByteArray &key, const QByteArray &message, const QByteArray &signature) {
    if (key.size() != 32 || signature.size() != 64) return false;
    std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)> pkey(
        EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, nullptr, reinterpret_cast<const unsigned char *>(key.constData()), 32),
        EVP_PKEY_free);
    if (!pkey) return false;
    std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> ctx(EVP_MD_CTX_new(), EVP_MD_CTX_free);
    if (!ctx || EVP_DigestVerifyInit(ctx.get(), nullptr, nullptr, nullptr, pkey.get()) != 1) return false;
    return EVP_DigestVerify(ctx.get(), reinterpret_cast<const unsigned char *>(signature.constData()), 64,
                            reinterpret_cast<const unsigned char *>(message.constData()), size_t(message.size())) == 1;
}
bool fail(QString *error, const QString &code) { if (error) *error = code; return false; }

// Signature and structural checks shared by fresh and stored tokens.
std::optional<VerifiedLicense> decode(const QByteArray &jws, const TrustedKeys &keys, QString *error) {
    const auto parts = jws.split('.');
    if (parts.size() != 3 || jws.size() > MaxResponseBytes) { fail(error, "malformed_jws"); return std::nullopt; }
    QJsonParseError pe;
    const auto header = QJsonDocument::fromJson(base64UrlDecode(parts[0]), &pe).object();
    if (pe.error != QJsonParseError::NoError || header.value("alg") != "EdDSA" || header.value("typ") != VerifyType) {
        fail(error, "invalid_header"); return std::nullopt;
    }
    const auto kid = header.value("kid").toString();
    if (kid.isEmpty() || !keys.contains(kid)) { fail(error, "unknown_kid"); return std::nullopt; }
    if (!ed25519Verify(keys.value(kid), parts[0] + '.' + parts[1], base64UrlDecode(parts[2]))) {
        fail(error, "bad_signature"); return std::nullopt;
    }
    const auto payloadDoc = QJsonDocument::fromJson(base64UrlDecode(parts[1]), &pe);
    if (pe.error != QJsonParseError::NoError || !payloadDoc.isObject()) { fail(error, "invalid_payload"); return std::nullopt; }
    VerifiedLicense out;
    out.jws = jws;
    out.payload = payloadDoc.object();
    const auto &p = out.payload;
    out.decision = p.value("decision").toString();
    out.restrictedReason = p.value("restrictedReason").toString();
    out.edition = p.value("edition").toString();
    out.appVersion = p.value("appVersion").toString();
    out.verifiedAt = parseTime(p.value("verifiedAt"));
    out.serverTime = parseTime(p.value("serverTime"));
    out.refreshAfter = parseTime(p.value("refreshAfter"));
    out.validUntil = parseTime(p.value("validUntil"));
    // A signed not-owned response intentionally has no license object. It is
    // still an authoritative denial and permits the product's local trial.
    const bool validLicense=p.value("license").isObject() ||
        (out.decision=="not_owned" && p.value("license").isNull());
    if (p.value("v").toInt() < 1 || p.value("iss").toString().isEmpty() || out.decision.isEmpty()
        || out.restrictedReason.isEmpty() || !validLicense) {
        fail(error, "invalid_payload"); return std::nullopt;
    }
    if (out.verifiedAt <= 0 || out.refreshAfter < out.verifiedAt || out.validUntil < out.refreshAfter) {
        fail(error, "invalid_times"); return std::nullopt;
    }
    return out;
}
}

bool knownServerValues(const VerifiedLicense &license) {
    return Decisions.contains(license.decision) && ServerReasons.contains(license.restrictedReason);
}

TrustedKeys defaultTrustedKeys() {
    // Rotation (ACCOUNT_LICENSES.md): ship the next public key here first, then the server switches kid.
    return {{"iisacc-2026-08", base64UrlDecode("kKzG--uyGM1q7bDdXbkF9RZBx30EMA8mcptpXAtjOOw")}};
}

QString currentPlatform() {
#if defined(Q_OS_WIN)
    return "windows";
#elif defined(Q_OS_DARWIN)
    return "macos";
#else
    return "linux";
#endif
}

bool validAppVersion(const QString &v) {
    static const QRegularExpression re("\\A(0|[1-9][0-9]{0,8})\\.(0|[1-9][0-9]{0,8})\\.(0|[1-9][0-9]{0,8})\\z");
    return v.size() <= 32 && re.match(v).hasMatch();
}
int compareVersions(const QString &a, const QString &b) {
    const auto x = a.split('.'), y = b.split('.');
    for (int i = 0; i < 3; ++i) {
        const auto l = x.value(i).toLongLong(), r = y.value(i).toLongLong();
        if (l != r) return l < r ? -1 : 1;
    }
    return 0;
}
QByteArray base64UrlDecode(const QByteArray &in) {
    auto r = QByteArray::fromBase64Encoding(in, QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals
                                                     | QByteArray::AbortOnBase64DecodingErrors);
    return r ? *r : QByteArray{};
}
QByteArray base64UrlEncode(const QByteArray &in) {
    return in.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
}
QString randomNonce() {
    QByteArray bytes(24, Qt::Uninitialized);
    QRandomGenerator::system()->fillRange(reinterpret_cast<quint32 *>(bytes.data()), bytes.size() / 4);
    return QString::fromLatin1(base64UrlEncode(bytes));
}

QJsonObject VerifyRequest::toJson() const {
    QJsonObject o{{"productId", productId},
                  {"device", QJsonObject{{"id", deviceId}, {"type", deviceType}, {"name", deviceName},
                                         {"platform", devicePlatform}, {"osVersion", deviceOsVersion},
                                         {"appId", appId}, {"appVersion", deviceAppVersion}}},
                  {"sessionId", sessionId}, {"platform", platform}, {"edition", edition},
                  {"appVersion", appVersion}, {"nonce", nonce}};
    if (!installationId.isEmpty()) o.insert("installationId", installationId);
    if (accountTrial) {
        o.insert("accountTrial", true);
        if (trialEvidence) o.insert("trialEvidence", QJsonObject{{"expiresAt",double(trialEvidence->expiresAt)},
            {"closed",trialEvidence->closed},{"subject",trialEvidence->subject}});
    }
    return o;
}
QString VerifyRequest::validationError() const {
    static const QRegularExpression nonceRe("\\A[A-Za-z0-9_-]{16,128}\\z");
    static const QRegularExpression deviceIdRe("\\A[a-f0-9]{64}\\z");
    if (productId.isEmpty() || deviceId.isEmpty() || deviceType.isEmpty() || appId.isEmpty() || sessionId.isEmpty())
        return "missing_identity";
    if (!deviceIdRe.match(deviceId).hasMatch() ||
        (deviceType != "pc" && deviceType != "tablet" && deviceType != "phone") ||
        deviceName.trimmed().isEmpty() || devicePlatform.trimmed().isEmpty() ||
        deviceOsVersion.trimmed().isEmpty() || deviceAppVersion.trimmed().isEmpty())
        return "invalid_device";
    if (platform != "macos" && platform != "windows" && platform != "linux") return "invalid_platform";
    if (edition != "store" && edition != "direct") return "invalid_edition";
    if (edition == "store" && platform != "windows") return "store_requires_windows";
    if (!validAppVersion(appVersion)) return "invalid_app_version";
    if (!nonceRe.match(nonce).hasMatch()) return "invalid_nonce";
    static const QRegularExpression subjectRe("\\A[A-Za-z0-9_-]{1,128}\\z");
    if (trialEvidence && (!accountTrial || trialEvidence->expiresAt <= 30 * 86400 ||
        trialEvidence->expiresAt > 9007199254740991LL ||
        (!trialEvidence->subject.isEmpty() && !subjectRe.match(trialEvidence->subject).hasMatch())))
        return "invalid_trial_evidence";
    if (QJsonDocument(toJson()).toJson(QJsonDocument::Compact).size() > 4096) return "request_too_large";
    return {};
}

std::optional<VerifiedLicense> verifyResponse(const QByteArray &body, const VerifyRequest &request,
                                              const TrustedKeys &keys, QString *error) {
    if (body.size() > MaxResponseBytes) { fail(error, "response_too_large"); return std::nullopt; }
    QJsonParseError pe;
    const auto envelope = QJsonDocument::fromJson(body, &pe).object();
    if (pe.error != QJsonParseError::NoError || !envelope.value("verification").isString()) {
        fail(error, "invalid_envelope"); return std::nullopt;
    }
    // envelope.decision is intentionally ignored: only the signed payload counts.
    auto out = decode(envelope.value("verification").toString().toLatin1(), keys, error);
    if (!out) return std::nullopt;
    const auto &p = out->payload;
    if (p.value("nonce").toString() != request.nonce) { fail(error, "nonce_mismatch"); return std::nullopt; }
    if (p.value("productId").toString() != request.productId) { fail(error, "product_mismatch"); return std::nullopt; }
    if (p.value("deviceId").toString() != request.deviceId) { fail(error, "device_mismatch"); return std::nullopt; }
    if (p.value("sessionId").toString() != request.sessionId) { fail(error, "session_mismatch"); return std::nullopt; }
    if (out->edition != request.edition || out->appVersion != request.appVersion) { fail(error, "client_mismatch"); return std::nullopt; }
    if (!request.installationId.isEmpty() && p.value("installationId").toString() != request.installationId) {
        fail(error, "installation_mismatch"); return std::nullopt;
    }
    return out;
}

std::optional<VerifiedLicense> verifyStoredToken(const QByteArray &jws, const QString &productId, const QString &deviceId,
                                                 const TrustedKeys &keys, QString *error) {
    auto out = decode(jws, keys, error);
    if (!out) return std::nullopt;
    if (out->payload.value("productId").toString() != productId) { fail(error, "product_mismatch"); return std::nullopt; }
    if (!deviceId.isEmpty() && out->payload.value("deviceId").toString() != deviceId) { fail(error, "device_mismatch"); return std::nullopt; }
    return out;
}

qint64 Clock::wallMs() const { return QDateTime::currentMSecsSinceEpoch(); }
qint64 Clock::monotonicMs() const {
#if defined(Q_OS_DARWIN)
    static mach_timebase_info_data_t base = [] { mach_timebase_info_data_t b{}; mach_timebase_info(&b); return b; }();
    return qint64((__uint128_t(mach_continuous_time()) * base.numer / base.denom) / 1'000'000);
#elif defined(Q_OS_LINUX) || defined(Q_OS_ANDROID)
    timespec ts{}; clock_gettime(CLOCK_BOOTTIME, &ts);
    return qint64(ts.tv_sec) * 1000 + ts.tv_nsec / 1'000'000;
#elif defined(Q_OS_WIN)
    return qint64(GetTickCount64());           // ms since boot, includes sleep/hibernate
#else
    return QDateTime::currentMSecsSinceEpoch();
#endif
}
QString Clock::bootId() const {
#if defined(Q_OS_DARWIN)
    char uuid[64]{}; size_t size = sizeof(uuid);
    if (sysctlbyname("kern.bootsessionuuid", uuid, &size, nullptr, 0) == 0) return QString::fromLatin1(uuid);
#elif defined(Q_OS_LINUX)
    QFile f("/proc/sys/kernel/random/boot_id");
    if (f.open(QIODevice::ReadOnly)) return QString::fromLatin1(f.readAll().trimmed());
#endif
    return QString::number((wallMs() - monotonicMs()) / (10 * Minute));
}
Clock &Clock::system() { static Clock c; return c; }

QJsonObject LicenseStatus::toJson() const {
    QJsonObject o{{"state", state}, {"restrictedReason", restrictedReason},
                  {"graceRemainingSeconds", double(graceRemainingSeconds)}, {"reloginSoon", reloginSoon},
                  {"restricted", restricted}};
    if (!decision.isEmpty()) o.insert("decision", decision);
    if (!lastFailure.isEmpty()) o.insert("lastFailure", lastFailure);
    if (retryAt > 0) o.insert("retryAt", double(retryAt));
    if (sessionExpiresAt > 0) o.insert("sessionExpiresAt", double(sessionExpiresAt));
    return o;
}

LicenseStatus computeStatus(const VerificationRecord &r, const Clock &clock) {
    LicenseStatus s;
    if (!r.valid()) return s;
    const auto wall = clock.wallMs(), mono = clock.monotonicMs();
    const bool sameBoot = !r.bootId.isEmpty() && r.bootId == clock.bootId() && mono >= r.receivedMonoMs;
    const qint64 high = std::max(r.highWaterMs, r.receivedWallMs);
    const qint64 elapsed = std::max({wall - r.receivedWallMs, sameBoot ? mono - r.receivedMonoMs : 0, high - r.receivedWallMs, qint64(0)});
    const qint64 refreshMs = std::clamp((r.license.refreshAfter - r.license.verifiedAt) * 1000, Hour, 6 * Day);
    const qint64 validityMs = std::clamp((r.license.validUntil - r.license.verifiedAt) * 1000, refreshMs, MaxValidityMs);
    s.decision = r.license.decision;
    s.graceRemainingSeconds = std::max<qint64>(0, (validityMs - elapsed) / 1000);
    s.restricted = true;
    if (r.license.decision == "revoked") { s.state = "revoked"; s.restrictedReason = "revoked"; return s; }
    if (wall + ClockSkewToleranceMs < high) { s.state = "clock_suspect"; s.restrictedReason = "clock_suspect"; return s; }
    if (elapsed >= validityMs) { s.state = "expired"; s.restrictedReason = "grace_exhausted"; s.graceRemainingSeconds = 0; return s; }
    s.state = elapsed < refreshMs ? "verified" : "grace";
    s.restrictedReason = knownServerValues(r.license) ? r.license.restrictedReason : QStringLiteral("not_owned");
    // A 2.x request stays decision=licensed with restrictedReason=major_not_covered: never judge by decision alone.
    // Equally, a non-licensed decision with reason "none" is inconsistent and restricts.
    if (r.license.decision != "licensed" && s.restrictedReason == "none") s.restrictedReason = QStringLiteral("not_owned");
    const auto details=r.license.payload.value("license").toObject();
    if (r.license.decision=="licensed" && s.restrictedReason=="none" && details.value("license_type")=="annual"
        && details.value("status_reason")!="past_due") {
        // The signed paid-through bound still applies while offline; the
        // verification's seven-day grace must never extend an annual license.
        const auto paidThrough=parseTime(details.value("paid_through"));
        const auto effectiveNow=std::max(wall,r.receivedWallMs+elapsed)/1000;
        if (paidThrough<=0 || effectiveNow>=paidThrough) s.restrictedReason="annual_expired";
    }
    s.restricted = s.restrictedReason != "none";
    return s;
}

LicenseVerifier::LicenseVerifier(QString productId, QString storagePath, Transport transport,
                                 std::function<std::optional<VerifierContext>()> context, TrustedKeys keys,
                                 Clock *clock, QObject *parent)
    : QObject(parent), productId_(std::move(productId)), storagePath_(std::move(storagePath)),
      transport_(std::move(transport)), context_(std::move(context)), keys_(std::move(keys)),
      clock_(clock ? clock : &Clock::system()) {
    timer_.setSingleShot(true);
    connect(&timer_, &QTimer::timeout, this, &LicenseVerifier::run);
    // QTimer does not advance during sleep on every platform; re-check the wall clock periodically.
    highWaterTimer_.setInterval(int(5 * Minute));
    connect(&highWaterTimer_, &QTimer::timeout, this, [this] {
        persistHighWater();
        if (retryAtMs_ > 0 && clock_->wallMs() >= retryAtMs_ && !inFlight_) run();
        emitIfChanged();
    });
    load();
    lastEmitted_ = status();
}
LicenseVerifier::~LicenseVerifier() { persistHighWater(); }

bool LicenseVerifier::setClientInfo(const QString &edition, const QString &appVersion) {
    if ((edition != "store" && edition != "direct") || !validAppVersion(appVersion)) return false;
    if (edition == "store" && currentPlatform() != "windows") return false;
    const bool changed = edition != edition_ || appVersion != appVersion_;
    edition_ = edition; appVersion_ = appVersion;
    if (changed) save();
    // A new app version (or edition) re-verifies at once, independent of backoff,
    // still within local and server rate limits.
    const bool stale = record_.valid() ? (verifiedAppVersion_ != appVersion_ || record_.license.edition != edition_) : true;
    if (started_ && stale && !inFlight_) {
        backoffStep_ = 0;
        if (lastFailure_ == "client") lastFailure_.clear();
        run();
    } else if (started_ && stale && inFlight_ && inFlightClient_ != edition_ + '/' + appVersion_) {
        rerunAfterFlight_ = true;   // the request in flight carries other client info
    }
    return true;
}

void LicenseVerifier::setAccountTrial(bool required, std::optional<TrialEvidence> evidence, QString subject) {
    const bool changed=required!=accountTrial_ || evidence!=trialEvidence_ || subject!=trialSubject_;
    accountTrial_=required;trialEvidence_=std::move(evidence);trialSubject_=std::move(subject);
    if (!changed || !started_ || !trialSyncPending()) return;
    if (inFlight_) rerunAfterFlight_=true;
    else if (!paused_) scheduleAt(clock_->wallMs());
}

bool LicenseVerifier::trialSyncPending() const {
    if (!accountTrial_) return false;
    if (!record_.valid()) return true;
    const auto payload=record_.license.payload;
    if (payload.contains("accountSubject") && payload.value("accountSubject").toString()!=trialSubject_) return true;
    // A legacy paid token remains usable while the service is being upgraded,
    // unless a local trial record still needs to be imported.
    if (record_.license.decision!="not_owned" && !trialEvidence_) return false;
    if (trialSubject_.isEmpty() || payload.value("accountSubject").toString()!=trialSubject_ ||
        !payload.value("accountTrial").isObject()) return true;
    const auto trial=payload.value("accountTrial").toObject();
    const auto expires=parseTime(trial.value("expiresAt"));
    if (expires<=0 || !trial.value("closed").isBool() || !trial.value("majorVersion").isDouble() ||
        trial.value("majorVersion").toInt(-1)!=appVersion_.section('.',0,0).toInt()) return true;
    if (trialEvidence_ && (expires>trialEvidence_->expiresAt ||
        (trialEvidence_->closed && !trial.value("closed").toBool()))) return true;
    return false;
}

void LicenseVerifier::start(bool randomInitialDelay) {
    if (started_) return;
    started_ = true;
    highWaterTimer_.start();
    const qint64 delay = randomInitialDelay ? QRandomGenerator::global()->bounded(qMax(1, initialDelayMaxMs_ + 1)) : 0;
    scheduleAt(clock_->wallMs() + delay);
}

int LicenseVerifier::reverify() {
    qint64 wait = 0;
    const auto now = clock_->wallMs();
    if (!allowedByRateLimit(now, &wait)) return int((wait + 999) / 1000);
    paused_ = false;
    if (lastFailure_ == "client") lastFailure_.clear();
    if (inFlight_) { rerunAfterFlight_ = true; return 0; }
    run();
    return 0;
}

void LicenseVerifier::sessionChanged() {
    if (!paused_) return;
    paused_ = false;
    backoffStep_ = 0;
    if (started_ && !inFlight_) scheduleAt(clock_->wallMs());
}

void LicenseVerifier::clear() {
    timer_.stop();
    record_ = {};
    verifiedAppVersion_.clear();
    lastFailure_.clear();
    paused_ = false; backoffStep_ = 0; retryAtMs_ = 0; sessionExpiresAt_ = 0;
    QFile::remove(storagePath_);
    emitIfChanged();
}

void LicenseVerifier::persistHighWater() {
    if (!record_.valid()) return;
    const auto now = clock_->wallMs();
    // Never move the high-water mark backwards; a rolled-back clock must not erase elapsed grace.
    if (now > record_.highWaterMs) { record_.highWaterMs = now; save(); }
}

LicenseStatus LicenseVerifier::status() const {
    auto s = computeStatus(record_, *clock_);
    s.lastFailure = lastFailure_;
    s.retryAt = retryAtMs_ > 0 ? retryAtMs_ / 1000 : 0;
    s.sessionExpiresAt = sessionExpiresAt_;
    s.reloginSoon = sessionExpiresAt_ > 0 && sessionExpiresAt_ * 1000 - clock_->wallMs() <= 3 * Day;
    return s;
}

bool LicenseVerifier::allowedByRateLimit(qint64 nowMs, qint64 *waitMs) {
    attempts_.erase(std::remove_if(attempts_.begin(), attempts_.end(), [nowMs](qint64 t) { return t <= nowMs - Hour || t > nowMs; }), attempts_.end());
    qint64 wait = std::max<qint64>(0, blockedUntilMs_ - nowMs);
    const auto lastMinute = std::count_if(attempts_.begin(), attempts_.end(), [nowMs](qint64 t) { return t > nowMs - Minute; });
    if (lastMinute >= 6) {
        std::vector<qint64> recent; for (auto t : attempts_) if (t > nowMs - Minute) recent.push_back(t);
        std::sort(recent.begin(), recent.end());
        wait = std::max(wait, recent[recent.size() - 6] + Minute - nowMs);
    }
    if (attempts_.size() >= 30) {
        auto sorted = attempts_; std::sort(sorted.begin(), sorted.end());
        wait = std::max(wait, sorted[sorted.size() - 30] + Hour - nowMs);
    }
    if (waitMs) *waitMs = wait;
    return wait <= 0;
}

void LicenseVerifier::run() {
    timer_.stop();
    if (inFlight_) { rerunAfterFlight_ = true; return; }
    if (paused_) { retryAtMs_ = 0; emitIfChanged(); return; }
    const auto now = clock_->wallMs();
    qint64 wait = 0;
    if (!allowedByRateLimit(now, &wait)) { scheduleAt(now + wait); return; }
    const auto context = context_ ? context_() : std::nullopt;
    if (!context) { retryAtMs_ = 0; lastFailure_ = "session"; paused_ = true; emitIfChanged(); return; }
    sessionExpiresAt_ = context->sessionExpiresAt;
    if (edition_.isEmpty() || appVersion_.isEmpty()) { retryAtMs_ = 0; emitIfChanged(); return; } // waits for the app
    if (record_.valid() && record_.license.payload.value("deviceId").toString() != context->deviceId) {
        record_ = {}; verifiedAppVersion_.clear(); QFile::remove(storagePath_);
    }
    VerifyRequest request{productId_, context->deviceId, context->deviceType, context->appId, context->sessionId,
                          currentPlatform(), edition_, appVersion_, randomNonce(), context->installationId};
    request.accountTrial=accountTrial_;request.trialEvidence=trialEvidence_;
    request.deviceName=context->deviceName;request.devicePlatform=context->devicePlatform;
    request.deviceOsVersion=context->deviceOsVersion;request.deviceAppVersion=context->deviceAppVersion;
    if (const auto problem = request.validationError(); !problem.isEmpty()) {
        qCWarning(lcLicenseVerify) << "license verify request rejected locally" << productId_ << problem;
        lastFailure_ = "client"; retryAtMs_ = 0; emitIfChanged(); return;
    }
    attempts_.push_back(now);
    inFlight_ = true; retryAtMs_ = 0;
    inFlightClient_ = edition_ + '/' + appVersion_;
    const auto body = QJsonDocument(request.toJson()).toJson(QJsonDocument::Compact);
    QPointer<LicenseVerifier> self(this);
    transport_(body, [self, request](HttpResult result) {
        if (self) self->finished(request, result);
    });
}

void LicenseVerifier::finished(const VerifyRequest &request, const HttpResult &result) {
    inFlight_ = false;
    const auto now = clock_->wallMs();
    switch (result.status) {
    case 200: {
        QString error;
        auto verified = verifyResponse(result.body, request, keys_, &error);
        if (!verified) {
            qCWarning(lcLicenseVerify) << "license verify response rejected" << productId_ << error;
            lastFailure_ = "invalid"; scheduleBackoff(); break;
        }
        record_.jws = verified->jws;
        record_.license = *verified;
        record_.receivedWallMs = now;
        record_.receivedMonoMs = clock_->monotonicMs();
        record_.bootId = clock_->bootId();
        record_.highWaterMs = now;  // a successful verification resets clock_suspect
        verifiedAppVersion_ = request.appVersion;
        lastFailure_.clear(); backoffStep_ = 0; blockedUntilMs_ = 0;
        save();
        if (trialSyncPending()) {lastFailure_="trial_sync";scheduleBackoff();}
        else scheduleNext();
        break;
    }
    case 400:
        qCWarning(lcLicenseVerify) << "license verify returned 400 (daemon bug); not retrying" << productId_ << result.body.left(256);
        lastFailure_ = "client"; retryAtMs_ = 0; break;
    case 401:
        lastFailure_ = "session"; paused_ = true; retryAtMs_ = 0; break;   // grace keeps running
    case 409:
        lastFailure_ = "reregister"; paused_ = true; retryAtMs_ = 0; break; // not a revocation
    case 429:
    case 503: {
        const qint64 fallback = result.status == 429 ? 60 : 300;
        const qint64 seconds = result.retryAfterSeconds > 0 ? std::min<qint64>(result.retryAfterSeconds, 6 * 3600) : fallback;
        blockedUntilMs_ = now + seconds * 1000;
        lastFailure_ = result.status == 429 ? "rate_limited" : "unavailable";
        scheduleAt(blockedUntilMs_);
        break;
    }
    default:
        lastFailure_ = "network"; scheduleBackoff(); break;
    }
    if (rerunAfterFlight_) {
        rerunAfterFlight_ = false;
        if (!paused_ && lastFailure_ != "client") {
            qint64 wait = 0;
            if (allowedByRateLimit(now, &wait)) { run(); return; }
            scheduleAt(now + wait);
        }
    }
    emitIfChanged();
}

void LicenseVerifier::scheduleAt(qint64 epochMs) {
    const auto now = clock_->wallMs();
    retryAtMs_ = std::max(epochMs, now);
    timer_.start(int(std::clamp<qint64>(retryAtMs_ - now, 0, 24 * Hour)));
    emitIfChanged();
}

void LicenseVerifier::scheduleBackoff() {
    static const qint64 steps[] = {5 * Minute, 15 * Minute, Hour, 6 * Hour};
    qint64 delay = steps[std::min(backoffStep_, 3)];
    ++backoffStep_;
    const auto s = computeStatus(record_, *clock_);
    if (record_.valid() && s.graceRemainingSeconds * 1000 <= 48 * Hour) delay = std::min(delay, Hour);
    scheduleAt(clock_->wallMs() + delay);
}

void LicenseVerifier::scheduleNext() {
    const qint64 refresh = std::clamp((record_.license.refreshAfter - record_.license.verifiedAt) * 1000, Hour, 6 * Day);
    const qint64 jitter = QRandomGenerator::global()->bounded(2 * Hour + 1) - Hour;
    scheduleAt(record_.receivedWallMs + std::clamp(refresh + jitter, Hour, 6 * Day));
}

void LicenseVerifier::load() {
    QFile f(storagePath_);
    if (storagePath_.isEmpty() || !f.open(QIODevice::ReadOnly) || f.size() > 65536) return;
    const auto o = QJsonDocument::fromJson(f.readAll()).object();
    if (o.value("v").toInt() != 1 || o.value("productId").toString() != productId_) return;
    edition_ = o.value("edition").toString();
    appVersion_ = o.value("appVersion").toString();
    if ((edition_ != "store" && edition_ != "direct") || !validAppVersion(appVersion_)) { edition_.clear(); appVersion_.clear(); }
    const auto jws = o.value("jws").toString().toLatin1();
    if (jws.isEmpty()) return;
    QString error;
    auto verified = verifyStoredToken(jws, productId_, {}, keys_, &error);
    if (!verified) { qCWarning(lcLicenseVerify) << "stored license verification discarded" << productId_ << error; return; }
    record_.jws = jws;
    record_.license = *verified;
    record_.receivedWallMs = qint64(o.value("receivedWallMs").toDouble());
    record_.receivedMonoMs = qint64(o.value("receivedMonoMs").toDouble());
    record_.highWaterMs = qint64(o.value("highWaterMs").toDouble());
    record_.bootId = o.value("bootId").toString();
    verifiedAppVersion_ = o.value("verifiedAppVersion").toString();
    if (record_.receivedWallMs <= 0) record_ = {};
}

void LicenseVerifier::save() {
    if (storagePath_.isEmpty()) return;
    QDir().mkpath(QFileInfo(storagePath_).absolutePath());
    QJsonObject o{{"v", 1}, {"productId", productId_}, {"edition", edition_}, {"appVersion", appVersion_}};
    if (record_.valid()) {
        o.insert("jws", QString::fromLatin1(record_.jws));
        o.insert("receivedWallMs", double(record_.receivedWallMs));
        o.insert("receivedMonoMs", double(record_.receivedMonoMs));
        o.insert("highWaterMs", double(record_.highWaterMs));
        o.insert("bootId", record_.bootId);
        o.insert("verifiedAppVersion", verifiedAppVersion_);
    }
    QSaveFile f(storagePath_);
    if (!f.open(QIODevice::WriteOnly)) return;
    f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    f.write(QJsonDocument(o).toJson(QJsonDocument::Compact));
    f.commit();
}

void LicenseVerifier::emitIfChanged() {
    const auto current = status();
    auto a = current, b = lastEmitted_;
    // graceRemainingSeconds ticks continuously; push only meaningful changes.
    a.graceRemainingSeconds = b.graceRemainingSeconds = 0;
    if (a == b) return;
    lastEmitted_ = current;
    emit statusChanged();
}

}
