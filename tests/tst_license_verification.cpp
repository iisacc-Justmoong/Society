// SOC-4: daemon license re-verification against a fake server and a test Ed25519 key.
#include "Account/LicenseVerification.h"
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QtTest>
#include <openssl/evp.h>

using namespace society::license;

namespace {
constexpr qint64 H = 3600'000, D = 24 * H;
struct FakeClock : Clock {
    qint64 wall = 1'800'000'000'000LL, mono = 50'000'000;
    QString boot = "boot-a";
    qint64 wallMs() const override { return wall; }
    qint64 monotonicMs() const override { return mono; }
    QString bootId() const override { return boot; }
    void advance(qint64 ms) { wall += ms; mono += ms; }
};
std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)> key(char seed) {
    const std::string s(32, seed);
    return {EVP_PKEY_new_raw_private_key(EVP_PKEY_ED25519, nullptr, reinterpret_cast<const unsigned char *>(s.data()), 32), EVP_PKEY_free};
}
QByteArray publicKey(char seed) {
    auto k = key(seed); QByteArray out(32, 0); size_t n = 32;
    EVP_PKEY_get_raw_public_key(k.get(), reinterpret_cast<unsigned char *>(out.data()), &n); return out;
}
QByteArray sign(const QJsonObject &payload, const QString &kid = "test-kid", char seed = '2', const QString &typ = VerifyType) {
    const auto h = base64UrlEncode(QJsonDocument(QJsonObject{{"alg", "EdDSA"}, {"kid", kid}, {"typ", typ}}).toJson(QJsonDocument::Compact));
    const auto p = base64UrlEncode(QJsonDocument(payload).toJson(QJsonDocument::Compact));
    const auto input = h + '.' + p;
    auto k = key(seed);
    std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> ctx(EVP_MD_CTX_new(), EVP_MD_CTX_free);
    EVP_DigestSignInit(ctx.get(), nullptr, nullptr, nullptr, k.get());
    QByteArray sig(64, 0); size_t n = 64;
    EVP_DigestSign(ctx.get(), reinterpret_cast<unsigned char *>(sig.data()), &n, reinterpret_cast<const unsigned char *>(input.constData()), input.size());
    return input + '.' + base64UrlEncode(sig);
}
TrustedKeys testKeys() { return {{"test-kid", publicKey('2')}}; }

// Fake server: answers each request with whatever the test queued.
struct FakeServer {
    FakeClock *clock;
    QList<QJsonObject> requests;
    std::function<HttpResult(const QJsonObject &)> respond;
    QString decision = "licensed", reason = "none";
    QString nonceOverride, kid = "test-kid", envelopeDecision;
    char seed = '2';
    QJsonObject payloadFor(const QJsonObject &r) const {
        const auto t = clock->wallMs() / 1000;
        QJsonObject result{{"v", 1}, {"iss", "https://iisacc.com"}, {"aud", "society-daemon"}, {"productId", r["productId"]},
                {"deviceId", r["device"].toObject()["id"]}, {"installationId", r["installationId"]}, {"sessionId", r["sessionId"]},
                {"nonce", nonceOverride.isEmpty() ? r["nonce"].toString() : nonceOverride}, {"edition", r["edition"]},
                {"appVersion", r["appVersion"]}, {"decision", decision}, {"restrictedReason", reason},
                {"license", QJsonObject{{"status", "active"}, {"status_reason", QJsonValue()}, {"license_type", "annual"},
                                        {"license_scope", "1.x"}, {"paid_through", double(t + 300 * 86400)}}},
                {"accountAppAccess", true}, {"serverTime", double(t)}, {"verifiedAt", double(t)},
                {"refreshAfter", double(t + 86400)}, {"validUntil", double(t + 7 * 86400)}};
        if (r["accountTrial"].toBool()) {
            const auto evidence=r["trialEvidence"].toObject();
            const auto expiry=evidence.isEmpty()?t+30*86400:qint64(evidence["expiresAt"].toDouble());
            result["accountSubject"]="fixture-owner";
            result["accountTrial"]=QJsonObject{{"majorVersion",r["appVersion"].toString().section('.',0,0).toInt()},
                                               {"expiresAt",double(expiry)},{"closed",evidence["closed"].toBool()}};
        }
        return result;
    }
    HttpResult ok(const QJsonObject &r) const {
        QJsonObject env{{"verification", QString::fromLatin1(sign(payloadFor(r), kid, seed))},
                        {"decision", envelopeDecision.isEmpty() ? decision : envelopeDecision}};
        return {200, QJsonDocument(env).toJson(QJsonDocument::Compact), -1};
    }
    Transport transport() {
        return [this](const QByteArray &body, std::function<void(HttpResult)> done) {
            const auto r = QJsonDocument::fromJson(body).object();
            requests.push_back(r);
            done(respond ? respond(r) : ok(r));
        };
    }
};
std::optional<VerifierContext> context() {
    return VerifierContext{QString(64, 'a'), "pc", "com.iisacc.society", "session-1", {}, 0,
                           "Test device", "osx", "27.2", "0.1.10"};
}
}

class LicenseVerificationTests : public QObject {
    Q_OBJECT
    QTemporaryDir dir;
    FakeClock clock;
    FakeServer server{&clock};
    std::unique_ptr<LicenseVerifier> make(const QString &file = "dreamscapes.json", TrustedKeys keys = testKeys()) {
        auto v = std::make_unique<LicenseVerifier>("dreamscapes", dir.filePath(file), server.transport(), [] { return context(); }, keys, &clock);
        v->setInitialDelayRangeMs(0);
        return v;
    }
    void startAndVerify(LicenseVerifier &v) {
        QVERIFY(v.setClientInfo("direct", "1.2.0"));
        v.start(false);
        QTRY_VERIFY(!v.pending() || !v.status().lastFailure.isEmpty());
    }
  private slots:
    void init() { clock = FakeClock{}; server = FakeServer{&clock}; QDir(dir.path()).removeRecursively(); QDir().mkpath(dir.path()); }

    void requestMatchesContract() {
        auto v = make(); startAndVerify(*v);
        QCOMPARE(server.requests.size(), 1);
        const auto r = server.requests.first();
        QCOMPARE(r["productId"].toString(), QString("dreamscapes"));
        const auto device = r["device"].toObject();
        QCOMPARE(device["id"].toString(), QString(64, 'a'));
        QCOMPARE(device["type"].toString(), QString("pc"));
        QCOMPARE(device["name"].toString(), QString("Test device"));
        QCOMPARE(device["platform"].toString(), QString("osx"));
        QCOMPARE(device["osVersion"].toString(), QString("27.2"));
        QCOMPARE(device["appId"].toString(), QString("com.iisacc.society"));
        QCOMPARE(device["appVersion"].toString(), QString("0.1.10"));
        QCOMPARE(r["platform"].toString(), currentPlatform());
        QVERIFY(r["nonce"].toString().size() >= 16);
        QCOMPARE(v->status().state, QString("verified"));
        QCOMPARE(v->localToken().split('.').size(), 3);   // raw server JWS, relayed unchanged
    }
    void incompleteDeviceDoesNotReachServer() {
        auto incomplete = *context();
        incomplete.deviceName.clear();
        LicenseVerifier v("dreamscapes", dir.filePath("incomplete.json"), server.transport(),
                          [incomplete] { return std::optional<VerifierContext>(incomplete); },
                          testKeys(), &clock);
        v.setInitialDelayRangeMs(0);
        startAndVerify(v);
        QCOMPARE(v.status().lastFailure, QString("client"));
        QVERIFY(server.requests.isEmpty());
    }
    void signedNonOwnerWithNullLicenseIsAccepted() {
        VerifyRequest request{"dreamscapes", QString(64,'a'), "desktop", "com.iisacc.society", "session-1",
                              currentPlatform(), "direct", "1.2.0", "nonce-nonce-nonce-1", {}};
        auto p=server.payloadFor(request.toJson());p["decision"]="not_owned";p["restrictedReason"]="not_owned";p["license"]=QJsonValue::Null;
        const auto body=QJsonDocument(QJsonObject{{"verification",QString::fromLatin1(sign(p))}}).toJson();
        const auto verified=verifyResponse(body,request,testKeys());
        QVERIFY(verified);QCOMPARE(verified->decision,QString("not_owned"));
        p["decision"]="licensed";p["restrictedReason"]="none";
        const auto invalid=QJsonDocument(QJsonObject{{"verification",QString::fromLatin1(sign(p))}}).toJson();
        QVERIFY(!verifyResponse(invalid,request,testKeys()));
    }
    void annualPaidThroughBoundsOfflineAccess() {
        server.respond=[this](const QJsonObject &request) {
            auto p=server.payloadFor(request);auto license=p["license"].toObject();
            license["paid_through"]=double(clock.wallMs()/1000+10);p["license"]=license;
            return HttpResult{200,QJsonDocument(QJsonObject{{"verification",QString::fromLatin1(sign(p))}}).toJson(),-1};
        };
        auto v=make();startAndVerify(*v);QVERIFY(!v->status().restricted);
        clock.advance(10'000);QVERIFY(v->status().restricted);
        QCOMPARE(v->status().restrictedReason,QString("annual_expired"));
    }
    void signedDunningRemainsLicensed() {
        server.respond=[this](const QJsonObject &request) {
            auto p=server.payloadFor(request);auto license=p["license"].toObject();
            license["paid_through"]=double(clock.wallMs()/1000-60);license["status_reason"]="past_due";p["license"]=license;
            return HttpResult{200,QJsonDocument(QJsonObject{{"verification",QString::fromLatin1(sign(p))}}).toJson(),-1};
        };
        auto v=make();startAndVerify(*v);QVERIFY(!v->status().restricted);
    }
    void accountTrialMigratesBeforeRelayingAnUnownedToken() {
        server.decision="not_owned";server.reason="not_owned";
        auto v=make();startAndVerify(*v);
        QCOMPARE(server.requests.size(),1);
        const qint64 expiry=clock.wallMs()/1000+10*86400;
        v->setAccountTrial(true,TrialEvidence{expiry,true,{}},"fixture-owner");
        QVERIFY(v->trialSyncPending());
        QTRY_VERIFY(server.requests.size()>=2);
        QTRY_VERIFY(!v->trialSyncPending());
        const auto request=server.requests.last();
        QVERIFY(request["accountTrial"].toBool());
        const auto evidence=request["trialEvidence"].toObject();
        QCOMPARE(qint64(evidence["expiresAt"].toDouble()),expiry);
        QVERIFY(evidence["closed"].toBool());
        QCOMPARE(v->record().license.payload["accountSubject"].toString(),QString("fixture-owner"));
        v->setAccountTrial(true,std::nullopt,"other-owner");
        QVERIFY(v->trialSyncPending());
    }
    void everyDecisionAndReason_data() {
        QTest::addColumn<QString>("decision"); QTest::addColumn<QString>("reason");
        QTest::addColumn<QString>("state"); QTest::addColumn<QString>("expectedReason");
        QTest::newRow("licensed") << "licensed" << "none" << "verified" << "none";
        QTest::newRow("annual-expired") << "expired" << "annual_expired" << "verified" << "annual_expired";
        // 2.x request: the server keeps decision=licensed and only sets major_not_covered.
        QTest::newRow("licensed-major-not-covered") << "licensed" << "major_not_covered" << "verified" << "major_not_covered";
        // Expired and out of scope at once: the server reports annual_expired (expiry wins).
        QTest::newRow("expired-and-out-of-scope") << "expired" << "annual_expired" << "verified" << "annual_expired";
        QTest::newRow("revoked") << "revoked" << "revoked" << "revoked" << "revoked";
        QTest::newRow("not-owned") << "not_owned" << "not_owned" << "verified" << "not_owned";
        QTest::newRow("platform-not-covered") << "platform_not_covered" << "not_owned" << "verified" << "not_owned";
        // Unknown, retired or inconsistent values restrict like not_owned.
        QTest::newRow("unknown-decision") << "maybe" << "none" << "verified" << "not_owned";
        QTest::newRow("retired-version-locked") << "expired_version_locked" << "none" << "verified" << "not_owned";
        QTest::newRow("retired-reason") << "expired" << "version_above_locked" << "verified" << "not_owned";
        QTest::newRow("unknown-reason-on-licensed") << "licensed" << "future_reason" << "verified" << "not_owned";
        QTest::newRow("expired-without-reason") << "expired" << "none" << "verified" << "not_owned";
    }
    void everyDecisionAndReason() {
        QFETCH(QString, decision); QFETCH(QString, reason); QFETCH(QString, state); QFETCH(QString, expectedReason);
        server.decision = decision; server.reason = reason;
        auto v = make(); startAndVerify(*v);
        QCOMPARE(v->status().decision, decision);
        QCOMPARE(v->status().state, state);
        QCOMPARE(v->status().restrictedReason, expectedReason);
        QCOMPARE(v->status().restricted, expectedReason != "none");   // never by decision alone
        QCOMPARE(v->status().toJson()["restricted"].toBool(), expectedReason != "none");
        QVERIFY(v->status().lastFailure.isEmpty());
    }
    void envelopeDecisionIsIgnored() {
        server.decision = "revoked"; server.reason = "revoked"; server.envelopeDecision = "licensed";
        auto v = make(); startAndVerify(*v);
        QCOMPARE(v->status().state, QString("revoked"));
    }
    void sameExpiryHandlingForEveryEdition() {
        // Grace exhaustion is edition independent; the app (not the daemon) decides from the signed values.
        auto v = make(); startAndVerify(*v);
        clock.advance(8 * D);
        QCOMPARE(v->status().state, QString("expired"));
        QCOMPARE(v->status().restrictedReason, QString("grace_exhausted"));
        QVERIFY(v->status().restricted);
        QCOMPARE(server.requests.first()["edition"].toString(), QString("direct"));
        QCOMPARE(server.requests.first()["appVersion"].toString(), QString("1.2.0"));
    }
    void nonceMismatchIsRejected() {
        server.nonceOverride = "AAAAAAAAAAAAAAAAAAAAAAAA";
        auto v = make(); startAndVerify(*v);
        QVERIFY(v->pending());
        QCOMPARE(v->status().lastFailure, QString("invalid"));
        QVERIFY(v->status().retryAt > 0);      // backoff scheduled
    }
    void bindingMismatchIsRejected() {
        VerifyRequest request{"dreamscapes", QString(64, 'a'), "desktop", "com.iisacc.society", "session-1", currentPlatform(), "direct", "1.2.0", "nonce-nonce-nonce-1", {}};
        auto payload = server.payloadFor(request.toJson());
        QString error;
        auto body = [&](const QJsonObject &p) { return QJsonDocument(QJsonObject{{"verification", QString::fromLatin1(sign(p))}}).toJson(); };
        QVERIFY(verifyResponse(body(payload), request, testKeys(), &error));
        for (const auto &[field, expected] : {std::pair{"deviceId", "device_mismatch"}, {"productId", "product_mismatch"}, {"sessionId", "session_mismatch"}, {"appVersion", "client_mismatch"}}) {
            auto p = payload; p[QString::fromLatin1(field)] = "other";
            QVERIFY(!verifyResponse(body(p), request, testKeys(), &error));
            QCOMPARE(error, QString(expected));
        }
        QVERIFY(!verifyResponse(QJsonDocument(QJsonObject{{"verification", QString::fromLatin1(sign(payload, "test-kid", '2', "IISACC-ACCOUNT-LICENSES"))}}).toJson(), request, testKeys(), &error));
        QCOMPARE(error, QString("invalid_header"));
        auto tampered = sign(payload); tampered[tampered.indexOf('.') + 5] = tampered[tampered.indexOf('.') + 5] == 'A' ? 'B' : 'A';
        QVERIFY(!verifyResponse(QJsonDocument(QJsonObject{{"verification", QString::fromLatin1(tampered)}}).toJson(), request, testKeys(), &error));
    }
    void unknownKidIsRejectedAndRotationWorks() {
        server.kid = "next-kid"; server.seed = '3';
        auto v = make(); startAndVerify(*v);
        QVERIFY(v->pending());
        QCOMPARE(v->status().lastFailure, QString("invalid"));
        auto keys = testKeys(); keys.insert("next-kid", publicKey('3'));
        auto rotated = make("rotated.json", keys); startAndVerify(*rotated);
        QCOMPARE(rotated->status().state, QString("verified"));
        QVERIFY(defaultTrustedKeys().value("iisacc-2026-08").size() == 32);
    }
    void sessionExpired401PausesUntilSessionChanges() {
        auto v = make(); startAndVerify(*v);
        server.respond = [](const QJsonObject &) { return HttpResult{401, "{}", -1}; };
        clock.advance(30 * H);
        QCOMPARE(v->reverify(), 0);
        QCOMPARE(v->status().lastFailure, QString("session"));
        QCOMPARE(v->status().state, QString("grace"));     // grace keeps running
        QCOMPARE(v->status().retryAt, qint64(0));
        const auto calls = server.requests.size();
        v->sessionChanged();
        QTRY_COMPARE(server.requests.size(), calls + 1);
    }
    void reregister409IsNotRevocation() {
        auto v = make(); startAndVerify(*v);
        server.respond = [](const QJsonObject &) { return HttpResult{409, "{}", -1}; };
        clock.advance(2 * 60'000);
        v->reverify();
        QCOMPARE(v->status().lastFailure, QString("reregister"));
        QCOMPARE(v->status().state, QString("verified"));
    }
    void rateLimit429HonoursRetryAfter() {
        server.respond = [](const QJsonObject &) { return HttpResult{429, "{}", 3600}; };
        auto v = make(); startAndVerify(*v);
        QCOMPARE(v->status().lastFailure, QString("rate_limited"));
        QCOMPARE(v->status().retryAt, clock.wall / 1000 + 3600);
        QVERIFY(v->reverify() >= 3599);
        QCOMPARE(server.requests.size(), 1);
    }
    void unavailable503DefaultsTo300Seconds() {
        server.respond = [](const QJsonObject &) { return HttpResult{503, "{}", -1}; };
        auto v = make(); startAndVerify(*v);
        QCOMPARE(v->status().lastFailure, QString("unavailable"));
        QCOMPARE(v->status().retryAt, clock.wall / 1000 + 300);
    }
    void badRequest400DoesNotRetry() {
        server.respond = [](const QJsonObject &) { return HttpResult{400, "{}", -1}; };
        auto v = make(); startAndVerify(*v);
        QCOMPARE(v->status().lastFailure, QString("client"));
        QCOMPARE(v->status().retryAt, qint64(0));
    }
    void localRateLimitSixPerMinute() {
        auto v = make(); startAndVerify(*v);
        for (int i = 0; i < 5; ++i) QCOMPARE(v->reverify(), 0);
        QVERIFY(v->reverify() > 0);
        QCOMPARE(server.requests.size(), 6);
        clock.advance(61'000);
        QCOMPARE(v->reverify(), 0);
    }
    void networkBackoffSteps() {
        server.respond = [](const QJsonObject &) { return HttpResult{0, {}, -1}; };
        auto v = make(); startAndVerify(*v);
        const qint64 expected[] = {300, 900, 3600, 21600, 21600};
        for (auto seconds : expected) {
            QCOMPARE(v->status().retryAt - clock.wall / 1000, seconds);
            clock.advance(seconds * 1000);
            v->reverify();
        }
    }
    void backoffCappedInLastTwoDaysOfGrace() {
        auto v = make(); startAndVerify(*v);
        server.respond = [](const QJsonObject &) { return HttpResult{0, {}, -1}; };
        clock.advance(5 * D + 12 * H);  // 36h of grace left
        for (int i = 0; i < 4; ++i) { v->reverify(); QVERIFY(v->status().retryAt - clock.wall / 1000 <= 3600); clock.advance(61'000); }
    }
    void scheduleFollowsRefreshAfterWithJitter() {
        auto v = make(); startAndVerify(*v);
        const auto delta = v->status().retryAt - clock.wall / 1000;
        QVERIFY(delta >= 23 * 3600 && delta <= 25 * 3600);
    }
    void graceAndExhaustion() {
        auto v = make(); startAndVerify(*v);
        clock.advance(23 * H); QCOMPARE(v->status().state, QString("verified"));
        clock.advance(2 * H);  QCOMPARE(v->status().state, QString("grace"));
        QCOMPARE(v->status().graceRemainingSeconds, (7 * D - 25 * H) / 1000);
        clock.advance(6 * D);
        QCOMPARE(v->status().state, QString("expired"));
        QCOMPARE(v->status().restrictedReason, QString("grace_exhausted"));
        QCOMPARE(v->status().graceRemainingSeconds, qint64(0));
    }
    void monotonicClockCountsWhenWallClockIsHeld() {
        auto v = make(); startAndVerify(*v);
        clock.mono += 8 * D;   // wall clock frozen/reset by the user
        QCOMPARE(v->status().state, QString("expired"));
        clock.mono -= 8 * D; clock.boot = "boot-b"; clock.mono = 10;  // reboot: monotonic not comparable
        QCOMPARE(v->status().state, QString("verified"));
    }
    void clockRollbackIsSuspect() {
        auto v = make(); startAndVerify(*v);
        clock.advance(3 * D); v->persistHighWater();
        clock.wall -= 3 * 60'000; QCOMPARE(v->status().state, QString("grace"));   // within tolerance
        clock.wall -= 10 * 60'000;
        QCOMPARE(v->status().state, QString("clock_suspect"));
        QCOMPARE(v->status().restrictedReason, QString("clock_suspect"));
        clock.wall -= 3 * D;   // rolling back further never regains grace
        QVERIFY(v->status().graceRemainingSeconds <= 4 * 86400);
        QCOMPARE(v->reverify(), 0);   // next success clears it
        QCOMPARE(v->status().state, QString("verified"));
    }
    void appVersionChangeReverifiesImmediately() {
        auto v = make(); startAndVerify(*v);
        server.respond = [](const QJsonObject &) { return HttpResult{0, {}, -1}; };
        v->reverify(); QCOMPARE(v->status().lastFailure, QString("network"));   // in backoff
        server.respond = nullptr;
        const auto calls = server.requests.size();
        QVERIFY(v->setClientInfo("direct", "1.2.0"));
        QCOMPARE(server.requests.size(), calls);       // same version: backoff stays in charge
        QVERIFY(v->setClientInfo("direct", "1.3.0"));
        QCOMPARE(server.requests.size(), calls + 1);   // new version: immediate, despite backoff
        QCOMPARE(server.requests.last()["appVersion"].toString(), QString("1.3.0"));
        QVERIFY(v->setClientInfo("direct", "1.3.0"));
        QCOMPARE(server.requests.size(), calls + 1);   // verified for this version: no call
    }
    void storeEditionOnlyOnWindows() {
        auto v = make();
        QCOMPARE(v->setClientInfo("store", "1.0.0"), currentPlatform() == "windows");
        QVERIFY(!v->setClientInfo("beta", "1.0.0"));
        QVERIFY(!v->setClientInfo("direct", "1.0"));
    }
    void persistsAndRejectsTamperedState() {
        { auto v = make(); startAndVerify(*v); clock.advance(H); v->persistHighWater(); }
        { auto v = make(); QVERIFY(!v->pending()); QCOMPARE(v->edition(), QString("direct")); QCOMPARE(v->status().state, QString("verified")); }
        QFile f(dir.filePath("dreamscapes.json")); QVERIFY(f.open(QIODevice::ReadOnly));
        auto o = QJsonDocument::fromJson(f.readAll()).object(); f.close();
        auto jws = o["jws"].toString(); jws[jws.size() - 3] = jws[jws.size() - 3] == 'A' ? 'B' : 'A'; o["jws"] = jws;
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate)); f.write(QJsonDocument(o).toJson()); f.close();
        auto v = make(); QVERIFY(v->pending()); QCOMPARE(v->status().state, QString("unverified"));
    }
    void logoutClearsState() {
        auto v = make(); startAndVerify(*v);
        v->clear();
        QVERIFY(v->pending());
        QVERIFY(!QFile::exists(dir.filePath("dreamscapes.json")));
    }
    void reloginSoonThreeDaysBeforeSessionExpiry() {
        qint64 expires = 0;
        auto v = std::make_unique<LicenseVerifier>("dreamscapes", dir.filePath("s.json"), server.transport(),
            [&] { auto c = context(); c->sessionExpiresAt = expires; return c; }, testKeys(), &clock);
        expires = clock.wall / 1000 + 4 * 86400;
        QVERIFY(v->setClientInfo("direct", "1.2.0")); v->start(false); QTRY_VERIFY(!v->pending());
        QVERIFY(!v->status().reloginSoon);
        clock.advance(D + H);
        QVERIFY(v->status().reloginSoon);
    }
    void statusJsonIsStable() {
        auto v = make(); startAndVerify(*v);
        const auto o = v->status().toJson();
        QCOMPARE(o["state"].toString(), QString("verified"));
        QCOMPARE(o["restrictedReason"].toString(), QString("none"));
        QVERIFY(o.contains("graceRemainingSeconds"));
    }
};
QTEST_GUILESS_MAIN(LicenseVerificationTests)
#include "tst_license_verification.moc"
