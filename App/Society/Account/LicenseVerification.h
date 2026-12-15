#pragma once
// Asynchronous license re-verification for the Society daemon (SOC-4).
// Design: docs/Society-Windows-Distribution-Licensing.md sections 5.3, 5.4, 5.6, 6.
// The daemon verifies and relays the server's signed decision; the app decides.
#include "LicenseBrokerProtocol.h"
#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <functional>
#include <memory>
#include <optional>

namespace society::license {

// WindowsStorePackageFamilyName lives in LicenseBrokerProtocol.h.
inline constexpr const char *VerifyPath = "/api/account/license/verify";
inline constexpr const char *VerifyType = "IISACC-LICENSE-VERIFY";

// kid -> raw 32-byte Ed25519 public key. New keys ship before the server switches kid.
using TrustedKeys = QHash<QString, QByteArray>;
TrustedKeys defaultTrustedKeys();

QString currentPlatform();               // macos | windows | linux
bool validAppVersion(const QString &);   // major.minor.patch
int compareVersions(const QString &, const QString &);
QByteArray base64UrlDecode(const QByteArray &);
QByteArray base64UrlEncode(const QByteArray &);
QString randomNonce();                   // base64url, 32 chars

// Optional legacy evidence can shorten or close an account trial, never extend it.
struct TrialEvidence {
    qint64 expiresAt = 0;
    bool closed = false;
    QString subject;
    bool operator==(const TrialEvidence &) const = default;
};
struct VerifyRequest {
    QString productId, deviceId, deviceType, appId, sessionId, platform, edition, appVersion, nonce, installationId;
    bool accountTrial = false;
    std::optional<TrialEvidence> trialEvidence;
    // These are the Society account session's device metadata, not the
    // requesting product's version. The server validates the complete device.
    QString deviceName, devicePlatform, deviceOsVersion, deviceAppVersion;
    QJsonObject toJson() const;
    QString validationError() const;     // empty when the request satisfies the contract
};

struct VerifiedLicense {
    QByteArray jws;
    QJsonObject payload;
    QString decision, restrictedReason, edition, appVersion;
    qint64 verifiedAt = 0, serverTime = 0, refreshAfter = 0, validUntil = 0; // epoch seconds
};

// False for decision/restrictedReason names outside the known contract; such
// responses stay relayed but the daemon reports restrictedReason=not_owned.
bool knownServerValues(const VerifiedLicense &);
// Verifies envelope -> JWS (EdDSA, typ, kid) -> payload bound to the request.
// The envelope's own decision is ignored by design.
std::optional<VerifiedLicense> verifyResponse(const QByteArray &body, const VerifyRequest &request,
                                              const TrustedKeys &keys, QString *error = nullptr);
// Re-check a persisted JWS (signature + product/device binding only).
std::optional<VerifiedLicense> verifyStoredToken(const QByteArray &jws, const QString &productId,
                                                 const QString &deviceId, const TrustedKeys &keys,
                                                 QString *error = nullptr);

class Clock {
  public:
    virtual ~Clock() = default;
    virtual qint64 wallMs() const;       // UTC wall clock
    virtual qint64 monotonicMs() const;  // sleep-inclusive monotonic clock (boot relative)
    virtual QString bootId() const;      // monotonic values compare only within one boot
    static Clock &system();
};

struct LicenseStatus {
    QString state = "unverified";        // verified|grace|expired|revoked|unverified|clock_suspect
    QString restrictedReason = "none";   // server values (unknown -> not_owned) + grace_exhausted|clock_suspect
    QString decision;
    qint64 graceRemainingSeconds = 0;
    // True whenever restrictedReason != none (including licensed + major_not_covered) or the
    // verification itself is expired/revoked/clock_suspect. Advisory: the app makes the decision.
    bool restricted = false;
    QString lastFailure;                 // session|reregister|client|rate_limited|unavailable|network|invalid
    qint64 retryAt = 0;                  // epoch seconds of the next attempt, 0 when idle
    bool reloginSoon = false;            // account session expires within 3 days
    qint64 sessionExpiresAt = 0;
    QJsonObject toJson() const;
    bool operator==(const LicenseStatus &) const = default;
};

// Pure state computation. Exposed for tests.
struct VerificationRecord {
    QByteArray jws;
    VerifiedLicense license;
    qint64 receivedWallMs = 0, receivedMonoMs = 0, highWaterMs = 0;
    QString bootId;
    bool valid() const { return !jws.isEmpty(); }
};
LicenseStatus computeStatus(const VerificationRecord &, const Clock &);

struct HttpResult {
    int status = 0;                      // 0 = transport failure
    QByteArray body;
    int retryAfterSeconds = -1;
};
using Transport = std::function<void(const QByteArray &body, std::function<void(HttpResult)> done)>;

struct VerifierContext {                 // supplied by the account owner at request time
    QString deviceId, deviceType, appId, sessionId, installationId;
    qint64 sessionExpiresAt = 0;         // epoch seconds
    // Snapshot the same device that authenticated the account; the caller owns
    // it, and a verification must not invent missing device information.
    QString deviceName, devicePlatform, deviceOsVersion, deviceAppVersion;
};

// Per-product scheduler: first check 0-60 s after start, then refreshAfter +-1h
// (clamped 1h-6d), backoff 5m->15m->1h->6h (1h cap in the last 48h of grace),
// local rate limit 6/min and 30/h, Retry-After honoured, immediate reverify on appVersion change.
class LicenseVerifier : public QObject {
    Q_OBJECT
  public:
    LicenseVerifier(QString productId, QString storagePath, Transport transport,
                    std::function<std::optional<VerifierContext>()> context,
                    TrustedKeys keys = defaultTrustedKeys(), Clock *clock = nullptr, QObject *parent = nullptr);
    ~LicenseVerifier() override;
    QString productId() const { return productId_; }
    // The app reports its edition (store|direct) and version when it connects.
    // Returns false for an invalid combination (store is Windows only).
    bool setClientInfo(const QString &edition, const QString &appVersion);
    // Called by the broker after authenticating the current account. A
    // changed legacy record must be synchronized before a trial token is relayed.
    void setAccountTrial(bool required, std::optional<TrialEvidence> evidence, QString accountSubject);
    bool trialSyncPending() const;
    QString edition() const { return edition_; }
    QString appVersion() const { return appVersion_; }
    void start(bool randomInitialDelay = true);
    // App refresh button: verify now unless a local or server rate limit applies.
    // Returns the number of seconds until it may run (0 = started).
    int reverify();
    void sessionChanged();               // resume after 401/409 once the account session changes
    void clear();                        // logout: drop state and the persisted record
    void persistHighWater();
    LicenseStatus status() const;
    QByteArray localToken() const { return record_.jws; }
    bool pending() const { return !record_.valid(); }
    bool inFlight() const { return inFlight_; }
    const VerificationRecord &record() const { return record_; }
    void setInitialDelayRangeMs(int maxMs) { initialDelayMaxMs_ = maxMs; }
  signals:
    void statusChanged();
  private:
    void run();
    void finished(const VerifyRequest &, const HttpResult &);
    void scheduleAt(qint64 epochMs);
    void scheduleBackoff();
    void scheduleNext();
    bool allowedByRateLimit(qint64 nowMs, qint64 *waitMs);
    void load();
    void save();
    void emitIfChanged();
    QString productId_, storagePath_, edition_, appVersion_, verifiedAppVersion_, inFlightClient_;
    Transport transport_;
    std::function<std::optional<VerifierContext>()> context_;
    TrustedKeys keys_;
    Clock *clock_;
    VerificationRecord record_;
    QTimer timer_, highWaterTimer_;
    QList<qint64> attempts_;
    qint64 blockedUntilMs_ = 0, sessionExpiresAt_ = 0, retryAtMs_ = 0;
    int backoffStep_ = 0, initialDelayMaxMs_ = 60000;
    bool inFlight_ = false, paused_ = false, started_ = false, rerunAfterFlight_ = false;
    QString lastFailure_;
    bool accountTrial_ = false;
    std::optional<TrialEvidence> trialEvidence_;
    QString trialSubject_;
    LicenseStatus lastEmitted_;
};

}
