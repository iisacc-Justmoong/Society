#include "Society/Account/AccountController.h"
#include "AccountServer.h"
#include "MemorySessionStore.h"
#include <QLocalSocket>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTemporaryDir>
#include <QProcess>
#include <QElapsedTimer>
#include <QCryptographicHash>
#include <QSettings>
#include <QScopeGuard>
#include <QUuid>
#include <QDateTime>
#include <QSysInfo>
#include <QTest>
#include <sys/stat.h>
#include <openssl/evp.h>

class LocalLicenseTests final : public QObject {
    Q_OBJECT
    static QString brokerTemplate() {
        return QDir::cleanPath(QStringLiteral(SOCIETY_TEST_RESOURCES) + "/../../.license-XXXXXX");
    }
    static QByteArray frame(const QJsonObject &value) {
        const auto body=QJsonDocument(value).toJson(QJsonDocument::Compact);const auto n=quint32(body.size());
        QByteArray bytes;bytes.append(char(n>>24));bytes.append(char(n>>16));bytes.append(char(n>>8));bytes.append(char(n));return bytes+body;
    }
    QJsonObject request(const QString& path,const QJsonObject& input) {
        QLocalSocket socket;socket.connectToServer(path);
        if(!socket.waitForConnected(2000))return {};
        const auto body=QJsonDocument(input).toJson(QJsonDocument::Compact);const auto n=quint32(body.size());
        QByteArray frame;frame.append(char(n>>24));frame.append(char(n>>16));frame.append(char(n>>8));frame.append(char(n));socket.write(frame+body);
        QByteArray bytes;QElapsedTimer elapsed;elapsed.start();quint32 size=0;
        while(elapsed.elapsed()<7000){QCoreApplication::processEvents();bytes+=socket.readAll();
            if(bytes.size()>=4){auto* b=reinterpret_cast<const unsigned char*>(bytes.constData());size=(quint32(b[0])<<24)|(quint32(b[1])<<16)|(quint32(b[2])<<8)|b[3];if(bytes.size()>=int(size+4))break;}
            QTest::qWait(5);
        }
        return size && bytes.size()>=int(size+4)?QJsonDocument::fromJson(bytes.mid(4,size)).object():QJsonObject{};
    }
    // SOC-4: signs a verification payload with the deterministic fixture key (seed '1').
    static QByteArray signVerification(const QJsonObject &payload) {
        const auto b64=[](const QByteArray &v){return v.toBase64(QByteArray::Base64UrlEncoding|QByteArray::OmitTrailingEquals);};
        const auto input=b64(QJsonDocument(QJsonObject{{"alg","EdDSA"},{"kid","fixture-verify"},{"typ","IISACC-LICENSE-VERIFY"}}).toJson(QJsonDocument::Compact))
            +'.'+b64(QJsonDocument(payload).toJson(QJsonDocument::Compact));
        auto key=license_fixture::key();
        std::unique_ptr<EVP_MD_CTX,decltype(&EVP_MD_CTX_free)> ctx(EVP_MD_CTX_new(),EVP_MD_CTX_free);
        EVP_DigestSignInit(ctx.get(),nullptr,nullptr,nullptr,key.get());
        QByteArray sig(64,0);size_t n=64;
        EVP_DigestSign(ctx.get(),reinterpret_cast<unsigned char*>(sig.data()),&n,reinterpret_cast<const unsigned char*>(input.constData()),size_t(input.size()));
        return input+'.'+b64(sig);
    }
    static QJsonObject readFrame(QLocalSocket &socket, QByteArray &buffer, int timeoutMs=7000) {
        QElapsedTimer elapsed;elapsed.start();
        while(elapsed.elapsed()<timeoutMs) {
            buffer+=socket.readAll();
            if(buffer.size()>=4) {
                const auto* b=reinterpret_cast<const unsigned char*>(buffer.constData());
                const quint32 size=(quint32(b[0])<<24)|(quint32(b[1])<<16)|(quint32(b[2])<<8)|b[3];
                if(buffer.size()>=int(size+4)){const auto frame=QJsonDocument::fromJson(buffer.mid(4,size)).object();buffer.remove(0,int(size+4));return frame;}
            }
            QTest::qWait(5);
        }
        return {};
    }
private slots:
    void containerSelectionIsExplicitAndAccountRecoveryRequiresSignIn() {
        QTemporaryDir dir(brokerTemplate()); QVERIFY(dir.isValid());
        AccountController account;
        int selections=0,localRecoveries=0;
        account.setContainerRecoveryHandler([&](QString path, QString id, bool selected,
            std::shared_ptr<std::atomic_bool> allowed, std::function<void(QString)> done) {
            if (selected && path==QStringLiteral("/fixture/Society.societycontainer") && id.isEmpty() && allowed->load()) ++selections;
            if (!selected && path==QStringLiteral("/fixture/Society.societycontainer") && id==QStringLiteral("local-id") && allowed->load()) ++localRecoveries;
            done(QStringLiteral("container_connected"));
        });
        QVERIFY(account.startLocalLicenseBroker(dir.path(),false));
        QJsonObject input{{"productId","congregation"},{"appId","com.iisacc.congregation.painter"},
            {"deviceId",QString(64,'a')},{"requestId","0b5f6a3e-8f0e-4c55-9a7d-2a51c1f0e001"},
            {"operation","container-select-v1"},{"path","relative"}};
        QCOMPARE(request(account.localLicenseBrokerPath(),input).value("code").toString(),QString("invalid_container"));
        QCOMPARE(selections,0);
        input.insert("path","/fixture/Society.societycontainer");
        QCOMPARE(request(account.localLicenseBrokerPath(),input).value("code").toString(),QString("container_connected"));
        QCOMPARE(selections,1);
        input.insert("operation","container-local-v1");
        QCOMPARE(request(account.localLicenseBrokerPath(),input).value("code").toString(),QString("invalid_container"));
        input.insert("containerId","local-id");
        QCOMPARE(request(account.localLicenseBrokerPath(),input).value("code").toString(),QString("container_connected"));
        QCOMPARE(localRecoveries,1);
        input.insert("operation","container-recover-v1");
        QCOMPARE(request(account.localLicenseBrokerPath(),input).value("code").toString(),QString("society_account_required"));
        QCOMPARE(selections,1);
    }
    void containerRecoveryUsesOnlyTheAuthenticatedHostDevice() {
        AccountServer server; QVERIFY(server.server.listen(QHostAddress::LocalHost));
        AccountController account(server.url());
        const auto device=account.manager()->deviceInfo().value("id").toString();
        const QString containerId="12345678-1234-4234-9234-123456789abc";
        server.profile.insert("societyContainerDrive",QJsonObject{{"hostDeviceId",device},{"containerId",containerId},
            {"revision","1d02e288-9704-4c5a-979e-f9b60d1799ca"},{"imagePath","/fixture/Society.societycontainer"}});
        QVERIFY(account.login("builder@example.com","FixtureOnly1!")); QTRY_VERIFY(account.signedIn());
        int recoveries=0;
        account.setContainerRecoveryHandler([&](QString path, QString id, bool selected,
            std::shared_ptr<std::atomic_bool> allowed, std::function<void(QString)> done) {
            if (!selected && path==QStringLiteral("/fixture/Society.societycontainer") && id==containerId && allowed->load()) ++recoveries;
            done(QStringLiteral("container_connected"));
        });
        QTemporaryDir dir(brokerTemplate()); QVERIFY(dir.isValid()); QVERIFY(account.startLocalLicenseBroker(dir.path(),false));
        QJsonObject input{{"productId","congregation"},{"appId","com.iisacc.congregation.painter"},
            {"deviceId",device},{"requestId","0b5f6a3e-8f0e-4c55-9a7d-2a51c1f0e001"},{"operation","container-recover-v1"}};
        QCOMPARE(request(account.localLicenseBrokerPath(),input).value("code").toString(),QString("container_connected"));
        QCOMPARE(recoveries,1);
        input.insert("deviceId",QString(64,'f'));
        QCOMPARE(request(account.localLicenseBrokerPath(),input).value("code").toString(),QString("society_account_required"));
        QCOMPARE(recoveries,1);
        input.insert("deviceId",device);
        auto remote=server.profile.value("societyContainerDrive").toObject();
        remote.insert("hostDeviceId",QString(64,'b'));
        server.profile.insert("societyContainerDrive",remote);
        QCOMPARE(request(account.localLicenseBrokerPath(),input).value("code").toString(),QString("account_container_unavailable"));
        QCOMPARE(recoveries,1);
    }
    void daemonReverifiesLicenseAndPushesStatus() {
        AccountServer server;QVERIFY(server.server.listen(QHostAddress::LocalHost));MemorySessionStore tokenStore;
        QString reason="none";
        server.licenseVerify=[&](const QJsonObject &r)->std::tuple<int,QByteArray,int> {
            const auto t=QDateTime::currentSecsSinceEpoch();
            const QJsonObject payload{{"v",1},{"iss","https://iisacc.com"},{"aud","society-daemon"},{"productId",r["productId"]},
                {"deviceId",r["device"].toObject()["id"]},{"installationId",QJsonValue()},{"sessionId",r["sessionId"]},{"nonce",r["nonce"]},
                {"edition",r["edition"]},{"appVersion",r["appVersion"]},{"decision","licensed"},{"restrictedReason",reason},
                {"license",QJsonObject{{"status","active"},{"status_reason",QJsonValue()},{"license_type","annual"},{"license_scope","1.x"},{"paid_through",double(t+86400*300)}}},
                {"accountAppAccess",true},{"serverTime",double(t)},{"verifiedAt",double(t)},{"refreshAfter",double(t+86400)},{"validUntil",double(t+7*86400)}};
            // The envelope decision is deliberately misleading: only the JWS counts.
            return {200,QJsonDocument(QJsonObject{{"verification",QString::fromLatin1(signVerification(payload))},{"decision","revoked"}}).toJson(QJsonDocument::Compact),-1};
        };
        AccountController account(server.url());auto* licenses=account.manager()->licenseManager();
        licenses->setTrustedKeys({{"fixture-owned-license",QByteArray::fromStdString(license_fixture::public_key())}});
        account.setLicenseVerificationKeys({{"fixture-verify",QByteArray::fromStdString(license_fixture::public_key())}});
        QVERIFY(licenses->setTokenStore(&tokenStore));QVERIFY(account.login("builder@example.com","FixtureOnly1!"));QTRY_VERIFY(account.signedIn());
        QVERIFY(licenses->ensure());QTRY_COMPARE(account.licensesCode(),QString("verified"));
        QTemporaryDir dir(brokerTemplate());QVERIFY(dir.isValid());
        QVERIFY(account.startLocalLicenseBroker(dir.path()));
        const auto deviceId=account.manager()->deviceInfo().value("id").toString();
        QJsonObject input{{"productId","dreamscapes"},{"appId","com.iisacc.dreamscapes"},{"deviceId",deviceId},
            {"requestId","0b5f6a3e-8f0e-4c55-9a7d-2a51c1f0e001"},{"operation","local-license-v2"},{"edition","direct"},{"appVersion","1.2.0"}};
        auto first=request(account.localLicenseBrokerPath(),input);
        QVERIFY2(first.value("code")=="verification_pending"||first.value("code")=="local_token",qPrintable(first.value("code").toString()));
        QTRY_COMPARE_WITH_TIMEOUT(request(account.localLicenseBrokerPath(),input).value("code").toString(),QString("local_token"),10000);
        auto verified=request(account.localLicenseBrokerPath(),input);
        QCOMPARE(verified.value("localToken").toString().split('.').size(),3);
        QCOMPARE(verified.value("status").toObject().value("state").toString(),QString("verified"));
        QCOMPARE(verified.value("status").toObject().value("restricted").toBool(),false);
        QVERIFY(!verified.value("accountToken").toString().isEmpty());
        QCOMPARE(server.verifyRequests.size(),1);
        const auto sent=server.verifyRequests.first();
        QCOMPARE(sent.value("device").toObject().value("id").toString(),deviceId);
        QCOMPARE(sent.value("edition").toString(),QString("direct"));QCOMPARE(sent.value("appVersion").toString(),QString("1.2.0"));
        QVERIFY(!sent.value("sessionId").toString().isEmpty());
        // Store edition is Windows only.
        auto store=input;store.insert("edition","store");
        if(QSysInfo::productType()!="windows")QCOMPARE(request(account.localLicenseBrokerPath(),store).value("code").toString(),QString("invalid_app_request"));
        // Legacy clients get only an additive status member.
        auto legacy=input;legacy.remove("edition");legacy.remove("appVersion");
        const auto legacyResult=request(account.localLicenseBrokerPath(),legacy);
        QCOMPARE(legacyResult.value("code").toString(),QString("local_token"));
        QVERIFY(legacyResult.value("status").isObject());
#ifdef SOCIETY_LOCAL_CLIENT_PROBE
        // Compatibility: an already-built (old SDK) Congregation client must ignore the new status member.
        auto congregation=input;congregation.insert("productId","congregation");congregation.insert("appId","com.iisacc.congregation.painter");
        (void)request(account.localLicenseBrokerPath(),congregation);   // creates the congregation verifier
        auto legacyCongregation=congregation;legacyCongregation.remove("edition");legacyCongregation.remove("appVersion");
        QVERIFY(request(account.localLicenseBrokerPath(),legacyCongregation).value("status").isObject());
        {
            const auto probe=qEnvironmentVariable("SOCIETY_TEST_CLIENT_PROBE",QStringLiteral(SOCIETY_LOCAL_CLIENT_PROBE));
            QProcess product;product.start(probe,{account.localLicenseBrokerPath(),deviceId});
            QVERIFY(product.waitForStarted(3000));QTRY_COMPARE_WITH_TIMEOUT(product.state(),QProcess::NotRunning,15000);
            const auto output=product.readAllStandardOutput();
            QCOMPARE(product.exitCode(),0);QVERIFY(output.contains("licensed"));
        }
#endif
        // Subscribe, then a 2.x client connects: immediate reverify, licensed + major_not_covered => restricted.
        QLocalSocket subscriber;subscriber.connectToServer(account.localLicenseBrokerPath());QVERIFY(subscriber.waitForConnected(2000));
        auto subscribe=input;subscribe.insert("operation","license-subscribe");subscribe.insert("requestId","0b5f6a3e-8f0e-4c55-9a7d-2a51c1f0e002");
        subscriber.write(frame(subscribe));subscriber.flush();QByteArray buffer;
        const auto initial=readFrame(subscriber,buffer);
        QCOMPARE(initial.value("code").toString(),QString("license_status"));
        reason="major_not_covered";
        QTRY_VERIFY(server.verifyRequests.size()>=2);   // congregation verification (compat block) settles first
        QTest::qWait(200);
        const auto before=server.verifyRequests.size();
        auto upgraded=input;upgraded.insert("appVersion","2.0.0");
        (void)request(account.localLicenseBrokerPath(),upgraded);
        QTRY_COMPARE(server.verifyRequests.size(),before+1);
        QCOMPARE(server.verifyRequests.last().value("appVersion").toString(),QString("2.0.0"));
        QJsonObject pushed;
        for(int i=0;i<5&&pushed.value("status").toObject().value("restrictedReason")!="major_not_covered";++i)pushed=readFrame(subscriber,buffer,3000);
        QCOMPARE(pushed.value("status").toObject().value("restrictedReason").toString(),QString("major_not_covered"));
        QCOMPARE(pushed.value("status").toObject().value("restricted").toBool(),true);
        QCOMPARE(subscriber.state(),QLocalSocket::ConnectedState);   // exempt from the 10 s request timeout path
        // Refresh button: reverify within limits; 429 is honoured.
        server.licenseVerify=[](const QJsonObject&)->std::tuple<int,QByteArray,int>{return {429,"{}",3600};};
        auto reverify=input;reverify.insert("operation","license-reverify");reverify.insert("appVersion","2.0.0");
        QCOMPARE(request(account.localLicenseBrokerPath(),reverify).value("code").toString(),QString("reverify_started"));
        QTRY_COMPARE(server.verifyRequests.size(),before+2);
        QTRY_COMPARE(request(account.localLicenseBrokerPath(),upgraded).value("status").toObject().value("lastFailure").toString(),QString("rate_limited"));
        const auto limited=request(account.localLicenseBrokerPath(),reverify);
        QCOMPARE(limited.value("code").toString(),QString("rate_limited"));
        QVERIFY(limited.value("retryAfter").toInt()>3500);
        QCOMPARE(server.verifyRequests.size(),before+2);
        subscriber.disconnectFromServer();
    }
    void retiredVincentIsRejectedByBothBrokers() {
        QTemporaryDir dir(brokerTemplate()); QVERIFY(dir.isValid());
        AccountController account;
        QVERIFY(account.startLocalLicenseBroker(dir.path(), false));
        const QJsonObject input{{"productId", "vincent"}, {"appId", "com.iisacc.vincent"},
            {"requestId", "fa37a985-5c4d-48e7-8343-82cc7254536f"}};
        QCOMPARE(request(account.localLicenseBrokerPath(), input).value("code").toString(), QString("invalid_app_request"));
        QVERIFY(account.startLicenseBroker(0));
        QNetworkAccessManager client;
        QNetworkRequest http(account.licenseBrokerUrl());
        http.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        auto *reply = client.post(http, QJsonDocument(input).toJson(QJsonDocument::Compact));
        QTRY_VERIFY(reply->isFinished());
        QCOMPARE(reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(), 400);
        reply->deleteLater();
    }
    void localTokenFastPathReusesSessionAndDetectsLogout() {
        AccountServer server; QVERIFY(server.server.listen(QHostAddress::LocalHost));
        MemorySessionStore savedSession, tokenStore;
        {
            AccountController gui(server.url(),&savedSession,nullptr);
            QVERIFY(gui.login("builder@example.com","FixtureOnly1!"));
            QTRY_VERIFY(gui.signedIn()); QTRY_VERIFY(!savedSession.values.isEmpty());
        }
        QTemporaryDir dir(brokerTemplate());QVERIFY(dir.isValid());
        AccountController daemon(server.url());int constructions=0;
        daemon.setBrokerAccountFactory([&](QObject* parent) {
            ++constructions;auto *account=new AccountController(server.url(),&savedSession,parent);
            account->manager()->licenseManager()->setTrustedKeys({{"fixture-owned-license",QByteArray::fromStdString(license_fixture::public_key())}});
            account->manager()->licenseManager()->setTokenStore(&tokenStore);return account;
        });
        daemon.setBrokerAccountRevision([&](AccountController* account) {
            const auto key=account->manager()->sessionStorageKey();
            if(!savedSession.values.contains(key))return QByteArray{};
            return QCryptographicHash::hash(savedSession.values.value(key),QCryptographicHash::Sha256);
        });
        QVERIFY(daemon.startLocalLicenseBroker(dir.path(),false));
        QJsonObject input{{"operation","local-license-v2"},{"productId","dreamscapes"},{"appId","com.iisacc.dreamscapes"},
            {"deviceId",daemon.manager()->deviceInfo().value("id").toString()},
            {"requestId","fa37a985-5c4d-48e7-8343-82cc7254536f"}};
        auto initial=request(daemon.localLicenseBrokerPath(),input);
        QVERIFY2(!initial.value("localToken").toString().isEmpty(),qPrintable(QString::fromUtf8(QJsonDocument(initial).toJson())));
        QCOMPARE(constructions,1);const auto requests=server.licenseRequests;
        savedSession.holdRead=true;server.licenseHang=true;
        qint64 slowest=0;
        for(int i=0;i<10;++i) {
            QElapsedTimer elapsed;elapsed.start();auto granted=request(daemon.localLicenseBrokerPath(),input);
            slowest=std::max(slowest,elapsed.elapsed());
            QVERIFY(!granted.value("localToken").toString().isEmpty());
            QVERIFY(!granted.contains("allowed"));
        }
        qInfo()<<"LOCAL_BROKER_MAX_MS"<<slowest;
        QVERIFY2(slowest<1000,"the cached local token exceeded one second");
        QCOMPARE(constructions,1);QCOMPARE(server.licenseRequests,requests);QVERIFY(!savedSession.releaseRead);
        savedSession.holdRead=false;savedSession.values.clear();
        auto revoked=request(daemon.localLicenseBrokerPath(),input);
        QVERIFY(revoked.value("localToken").toString().isEmpty());
        QVERIFY(!revoked.value("allowed").toBool());
    }
    void logoutDuringTokenReadDoesNotGrantStaleLicense() {
        AccountServer server; QVERIFY(server.server.listen(QHostAddress::LocalHost));
        MemorySessionStore savedSession, tokenStore;
        {
            AccountController gui(server.url(), &savedSession, nullptr);
            QVERIFY(gui.login("builder@example.com", "FixtureOnly1!"));
            QTRY_VERIFY(gui.signedIn()); QTRY_VERIFY(!savedSession.values.isEmpty());
        }
        QTemporaryDir dir(brokerTemplate()); QVERIFY(dir.isValid());
        AccountController daemon(server.url()); QPointer<AccountController> cached;
        daemon.setBrokerAccountFactory([&](QObject *parent) {
            auto *account = new AccountController(server.url(), &savedSession, parent);
            cached = account;
            account->manager()->licenseManager()->setTrustedKeys({{"fixture-owned-license", QByteArray::fromStdString(license_fixture::public_key())}});
            account->manager()->licenseManager()->setTokenStore(&tokenStore);
            return account;
        });
        daemon.setBrokerAccountRevision([&](AccountController *account) {
            const auto key = account->manager()->sessionStorageKey();
            return savedSession.values.contains(key) ? QCryptographicHash::hash(savedSession.values.value(key), QCryptographicHash::Sha256) : QByteArray{};
        });
        QVERIFY(daemon.startLocalLicenseBroker(dir.path(), false));
        const QJsonObject input{{"operation", "local-license-v2"}, {"productId", "dreamscapes"},
            {"appId", "com.iisacc.dreamscapes"}, {"deviceId", daemon.manager()->deviceInfo().value("id").toString()},
            {"requestId", "fa37a985-5c4d-48e7-8343-82cc7254536f"}};
        QVERIFY(!request(daemon.localLicenseBrokerPath(), input).value("localToken").toString().isEmpty());
        QVERIFY(cached); cached->manager()->licenseManager()->clear(); tokenStore.holdRead = true;
        QLocalSocket socket; socket.connectToServer(daemon.localLicenseBrokerPath());
        QVERIFY(socket.waitForConnected(1000)); socket.write(frame(input)); socket.flush();
        QTRY_VERIFY_WITH_TIMEOUT(bool(tokenStore.releaseRead), 500);
        savedSession.values.clear(); tokenStore.releaseRead();
        QTRY_VERIFY_WITH_TIMEOUT(socket.bytesAvailable() >= 4, 1000);
        const auto header = socket.peek(4);
        const auto *b = reinterpret_cast<const unsigned char *>(header.constData());
        const auto size = (quint32(b[0]) << 24) | (quint32(b[1]) << 16) | (quint32(b[2]) << 8) | quint32(b[3]);
        QVERIFY(size > 0 && size < 65536); QTRY_VERIFY_WITH_TIMEOUT(socket.bytesAvailable() >= size + 4, 1000);
        const auto result = QJsonDocument::fromJson(socket.readAll().mid(4)).object();
        QCOMPARE(result.value("requestId").toString(), input.value("requestId").toString());
        QVERIFY2(result.value("localToken").toString().isEmpty(), "logout during token loading issued a stale grant");
    }
    void timedOutRestoreCanBeDestroyedAndRetried() {
        AccountServer server;QVERIFY(server.server.listen(QHostAddress::LocalHost));
        MemorySessionStore savedSession,tokenStore;
        {
            AccountController gui(server.url(),&savedSession,nullptr);
            QVERIFY(gui.login("builder@example.com","FixtureOnly1!"));
            QTRY_VERIFY(gui.signedIn());QTRY_VERIFY(!savedSession.values.isEmpty());
        }
        savedSession.holdRead=true;
        QTemporaryDir dir(brokerTemplate());QVERIFY(dir.isValid());
        AccountController daemon(server.url());QPointer<AccountController> pending;
        daemon.setBrokerAccountFactory([&](QObject *parent) {
            auto *account=new AccountController(server.url(),&savedSession,parent);pending=account;
            account->manager()->licenseManager()->setTrustedKeys({{"fixture-owned-license",QByteArray::fromStdString(license_fixture::public_key())}});
            account->manager()->licenseManager()->setTokenStore(&tokenStore);return account;
        });
        daemon.setBrokerAccountRevision([&](AccountController *account) {
            const auto key=account->manager()->sessionStorageKey();
            return savedSession.values.contains(key)?QCryptographicHash::hash(savedSession.values.value(key),QCryptographicHash::Sha256):QByteArray{};
        });
        QVERIFY(daemon.startLocalLicenseBroker(dir.path(),false));
        const QJsonObject input{{"operation","local-license-v2"},{"productId","dreamscapes"},{"appId","com.iisacc.dreamscapes"},
            {"deviceId",daemon.manager()->deviceInfo().value("id").toString()},
            {"requestId","fa37a985-5c4d-48e7-8343-82cc7254536f"}};
        QElapsedTimer elapsed;elapsed.start();const auto timeout=request(daemon.localLicenseBrokerPath(),input);
        QVERIFY(elapsed.elapsed()<1000);QCOMPARE(timeout.value("code").toString(),QString("verification_unavailable"));
        QVERIFY(timeout.value("localToken").toString().isEmpty());QVERIFY(pending);
        // A stalled storage read must be retired by the broker itself.
        QTRY_VERIFY_WITH_TIMEOUT(pending.isNull(), 6000);
        savedSession.holdRead=false;
        const auto retry=request(daemon.localLicenseBrokerPath(),input);
        QVERIFY2(!retry.value("localToken").toString().isEmpty(),"timed-out restore left the broker unable to recover");
    }
    void legacyBrokerRechecksLogoutDuringTokenRead() {
        AccountServer server;QVERIFY(server.server.listen(QHostAddress::LocalHost));
        MemorySessionStore savedSession,tokenStore;
        {
            AccountController gui(server.url(),&savedSession,nullptr);
            QVERIFY(gui.login("builder@example.com","FixtureOnly1!"));
            QTRY_VERIFY(gui.signedIn());QTRY_VERIFY(!savedSession.values.isEmpty());
        }
        QTemporaryDir dir(brokerTemplate());QVERIFY(dir.isValid());
        AccountController daemon(server.url());QPointer<AccountController> cached;
        daemon.setBrokerAccountFactory([&](QObject *parent) {
            auto *account=new AccountController(server.url(),&savedSession,parent);cached=account;
            account->manager()->licenseManager()->setTrustedKeys({{"fixture-owned-license",QByteArray::fromStdString(license_fixture::public_key())}});
            account->manager()->licenseManager()->setTokenStore(&tokenStore);return account;
        });
        daemon.setBrokerAccountRevision([&](AccountController *account) {
            const auto key=account->manager()->sessionStorageKey();
            return savedSession.values.contains(key)?QCryptographicHash::hash(savedSession.values.value(key),QCryptographicHash::Sha256):QByteArray{};
        });
        QVERIFY(daemon.startLocalLicenseBroker(dir.path(),false));QVERIFY(daemon.startLicenseBroker(0));
        QJsonObject input{{"operation","local-license-v2"},{"productId","dreamscapes"},{"appId","com.iisacc.dreamscapes"},
            {"deviceId",daemon.manager()->deviceInfo().value("id").toString()},
            {"requestId","fa37a985-5c4d-48e7-8343-82cc7254536f"}};
        QVERIFY(!request(daemon.localLicenseBrokerPath(),input).value("localToken").toString().isEmpty());
        QVERIFY(cached);cached->manager()->licenseManager()->clear();tokenStore.holdRead=true;
        input.remove("operation");input.insert("subject",server.profile.value("sub"));
        const auto body=QJsonDocument(input).toJson(QJsonDocument::Compact);
        QTcpSocket socket;socket.connectToHost(QHostAddress::LocalHost,daemon.licenseBrokerUrl().port());
        QVERIFY(socket.waitForConnected(1000));
        const auto headers=QByteArray("POST /v1/authorize HTTP/1.1\r\nHost: 127.0.0.1:")+
            QByteArray::number(daemon.licenseBrokerUrl().port())+"\r\nContent-Type: application/json\r\nContent-Length: "+
            QByteArray::number(body.size())+"\r\n\r\n";
        socket.write(headers+body);socket.flush();QTRY_VERIFY_WITH_TIMEOUT(bool(tokenStore.releaseRead),500);
        savedSession.values.clear();tokenStore.releaseRead();
        QByteArray response;QTRY_VERIFY_WITH_TIMEOUT(([&] {response+=socket.readAll();const auto split=response.indexOf("\r\n\r\n");
            return split>=0 && QJsonDocument::fromJson(response.mid(split+4)).isObject();})(),1000);
        const auto result=QJsonDocument::fromJson(response.mid(response.indexOf("\r\n\r\n")+4)).object();
        QCOMPARE(result.value("requestId").toString(),input.value("requestId").toString());
        QVERIFY2(!result.value("allowed").toBool() && result.value("licenseToken").toString().isEmpty(),
                 "legacy broker issued a stale grant after logout");
    }
    void headlessBrokerCachesAndReusesVerifiedLicenseOffline() {
        QVERIFY(!QCoreApplication::instance()->inherits("QGuiApplication"));
        QTemporaryDir dir(brokerTemplate()); QVERIFY(dir.isValid());
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());
        AccountServer server; QVERIFY(server.server.listen(QHostAddress::LocalHost));
        AccountController account(server.url());
        auto *licenses = account.manager()->licenseManager();
        licenses->setTrustedKeys({{"fixture-owned-license", QByteArray::fromStdString(license_fixture::public_key())}});
        const auto service = QStringLiteral("com.iisacc.license-fixture.") + QUuid::createUuid().toString(QUuid::WithoutBraces);
        auto *store = iisacc::accounts::SessionStore::create(service, &account);
        QVERIFY(licenses->setTokenStore(store));
        QVERIFY(account.login("builder@example.com", "FixtureOnly1!"));
        QTRY_VERIFY(account.signedIn());
        const auto binding = account.manager()->sessionBinding();
        const auto key = QStringLiteral("licenses-v1:") + binding.value("subject").toString()
            + ':' + account.manager()->deviceInfo().value("id").toString();
        bool removed = false;
        const auto cleanup = qScopeGuard([&] {
            if (removed) return;
            bool done = false;
            store->remove(key, [&](auto) { done = true; });
            QElapsedTimer elapsed; elapsed.start();
            while (!done && elapsed.elapsed() < 3000) QTest::qWait(10);
        });
        QVERIFY(licenses->ensure());
        QTRY_COMPARE_WITH_TIMEOUT(licenses->code(), QString("verified"), 10000);
        QVERIFY(licenses->allows("dreamscapes"));
        const auto requests = server.licenseRequests;
        bool readFinished = false;
        iisacc::accounts::SessionStore::Result saved;
        store->read(key, [&](auto value) { saved = std::move(value); readFinished = true; });
        QTRY_VERIFY_WITH_TIMEOUT(readFinished, 10000);
        QCOMPARE(saved.error, iisacc::accounts::SessionStore::Error::None);
        QVERIFY(!saved.data.isEmpty());
        licenses->clear(); server.licenseHang = true;
        QVERIFY(account.startLocalLicenseBroker(dir.path(), false));
        const auto grant=request(account.localLicenseBrokerPath(), {
            {"productId","dreamscapes"},{"appId","com.iisacc.dreamscapes"},
            {"deviceId",account.manager()->deviceInfo().value("id").toString()},
            {"requestId","fa37a985-5c4d-48e7-8343-82cc7254536f"}});
        QVERIFY(grant.value("allowed").toBool());
        QVERIFY(!grant.value("licenseToken").toString().isEmpty());
        QTRY_COMPARE_WITH_TIMEOUT(licenses->code(), QString("local_token"), 10000);
        QVERIFY(licenses->allows("dreamscapes"));
        QCOMPARE(server.licenseRequests, requests);
        licenses->clear();
        bool removeFinished = false;
        store->remove(key, [&](auto value) { removed = value.error == iisacc::accounts::SessionStore::Error::None; removeFinished = true; });
        QTRY_VERIFY_WITH_TIMEOUT(removeFinished, 10000);
        QVERIFY(removed);
    }
    void daemonBrokerUsesStoredSessionWithoutGuiAndSeesLogout() {
        AccountServer server;QVERIFY(server.server.listen(QHostAddress::LocalHost));
        MemorySessionStore savedSession, tokenStore;
        {
            AccountController gui(server.url(),&savedSession,nullptr);
            QVERIFY(gui.login("builder@example.com","FixtureOnly1!"));
            QTRY_VERIFY(gui.signedIn());QTRY_VERIFY(!savedSession.values.isEmpty());
        }
        QTemporaryDir dir(brokerTemplate());QVERIFY(dir.isValid());
        AccountController daemon(server.url());
        daemon.setBrokerAccountFactory([&](QObject* parent) {
            auto *account=new AccountController(server.url(),&savedSession,parent);
            account->manager()->licenseManager()->setTrustedKeys({{"fixture-owned-license",QByteArray::fromStdString(license_fixture::public_key())}});
            account->manager()->licenseManager()->setTokenStore(&tokenStore);
            return account;
        });
        QVERIFY(daemon.startLocalLicenseBroker(dir.path(),false));
        QJsonObject input{{"productId","dreamscapes"},{"appId","com.iisacc.dreamscapes"},
            {"deviceId",daemon.manager()->deviceInfo().value("id").toString()},
            {"requestId","fa37a985-5c4d-48e7-8343-82cc7254536f"}};
        auto granted=request(daemon.localLicenseBrokerPath(),input);
        QVERIFY2(granted.value("allowed").toBool(),qPrintable(QString::fromUtf8(QJsonDocument(granted).toJson())));
        QVERIFY(!granted.value("licenseToken").toString().isEmpty());
        savedSession.values.clear();
        const auto afterLogout=request(daemon.localLicenseBrokerPath(),input);
        QVERIFY(!afterLogout.value("allowed").toBool());
        QVERIFY(afterLogout.value("licenseToken").toString().isEmpty());
    }
    void sameUserReceivesOnlySignedDeviceBoundLicense() {
        AccountServer server;QVERIFY(server.server.listen(QHostAddress::LocalHost));MemorySessionStore tokenStore;
        AccountController account(server.url());auto* licenses=account.manager()->licenseManager();
        licenses->setTrustedKeys({{"fixture-owned-license",QByteArray::fromStdString(license_fixture::public_key())}});
        QVERIFY(licenses->setTokenStore(&tokenStore));QVERIFY(account.login("builder@example.com","FixtureOnly1!"));QTRY_VERIFY(account.signedIn());
        QVERIFY(licenses->ensure());QTRY_COMPARE(account.licensesCode(),QString("verified"));
        QTemporaryDir dir(brokerTemplate());QVERIFY(dir.isValid());
        QVERIFY(account.startLocalLicenseBroker(dir.path()));
        QJsonObject input{{"productId","congregation"},{"appId","com.iisacc.congregation.painter"},
            {"deviceId",account.manager()->deviceInfo().value("id").toString()},
            {"requestId","fa37a985-5c4d-48e7-8343-82cc7254536f"}};
        auto result=request(account.localLicenseBrokerPath(),input);
        QVERIFY(result.value("allowed").toBool());QVERIFY(!result.value("licenseToken").toString().isEmpty());
        QCOMPARE(result.value("requestId"),input.value("requestId"));
        auto update=input;update.insert("operation","update");update.insert("action","check");
        update.insert("platformKey","macos-arm64");update.insert("currentVersion","1.0.0");
        const auto updateResult=request(account.localLicenseBrokerPath(),update);
        QCOMPARE(updateResult.value("result").toObject().value("status").toString(),QString("release_unavailable"));
        QCOMPARE(server.updateRequests.size(),1);QCOMPARE(server.updateRequests.first().value("deviceId"),input.value("deviceId"));
        auto dreamscapes=input;dreamscapes.insert("productId","dreamscapes");dreamscapes.insert("appId","com.iisacc.dreamscapes");
        const auto dreamscapesResult=request(account.localLicenseBrokerPath(),dreamscapes);
        QVERIFY(dreamscapesResult.value("allowed").toBool());QVERIFY(!dreamscapesResult.value("licenseToken").toString().isEmpty());
        auto vincent=input;vincent.insert("productId","vincent");vincent.insert("appId","com.iisacc.vincent");
        QCOMPARE(request(account.localLicenseBrokerPath(),vincent).value("code").toString(),QString("invalid_app_request"));
        QLocalSocket helper;helper.connectToServer(account.localHelperBrokerPath());QTRY_COMPARE(helper.state(),QLocalSocket::ConnectedState);
        QVERIFY(helper.write(frame({{"op","hello"},{"productId","dreamscapes"},{"appId","com.iisacc.dreamscapes"},
            {"deviceId",input.value("deviceId")}}))>0);helper.flush();
        QTRY_VERIFY(helper.bytesAvailable()>=4);QByteArray helperBytes=helper.readAll();
        const auto size=[&] {if(helperBytes.size()<4)return quint32(0);const auto* b=reinterpret_cast<const unsigned char*>(helperBytes.constData());
            return (quint32(b[0])<<24)|(quint32(b[1])<<16)|(quint32(b[2])<<8)|b[3];};
        QTRY_VERIFY(([&] {helperBytes+=helper.readAll();return size()>0&&helperBytes.size()>=int(size()+4);})());
        QCOMPARE(QJsonDocument::fromJson(helperBytes.mid(4,size())).object().value("type").toString(),QString("ready"));
        auto mismatched=dreamscapes;mismatched.insert("appId","com.iisacc.congregation.painter");
        QCOMPARE(request(account.localLicenseBrokerPath(),mismatched).value("code").toString(),QString("invalid_app_request"));
#ifdef SOCIETY_LOCAL_CLIENT_PROBE
        const auto probe=qEnvironmentVariable("SOCIETY_TEST_CLIENT_PROBE",QStringLiteral(SOCIETY_LOCAL_CLIENT_PROBE));
        QProcess product;product.start(probe,{account.localLicenseBrokerPath(),input.value("deviceId").toString()});
        QVERIFY(product.waitForStarted(3000));QTRY_COMPARE_WITH_TIMEOUT(product.state(),QProcess::NotRunning,15000);
        const auto output=product.readAllStandardOutput();qInfo().noquote()<<output.trimmed();
        QCOMPARE(product.exitStatus(),QProcess::NormalExit);QCOMPARE(product.exitCode(),0);
        QVERIFY(output.contains("licensed"));QVERIFY(output.contains("LOCAL_LICENSE_CLIENT_US="));
#endif
        auto wrong=input;wrong.insert("deviceId",QString(64,'b'));result=request(account.localLicenseBrokerPath(),wrong);
        QVERIFY(!result.value("allowed").toBool());QVERIFY(result.value("licenseToken").isUndefined());
        wrong=input;wrong.insert("appId","foreign");result=request(account.localLicenseBrokerPath(),wrong);
        QCOMPARE(result.value("code").toString(),QString("invalid_app_request"));
        server.licenseOwned=false;QVERIFY(account.refreshLicenses());QTRY_COMPARE(account.licensesCode(),QString("verified"));
        QCOMPARE(request(account.localLicenseBrokerPath(),update).value("code").toString(),QString("update_not_authorized"));
        QCOMPARE(server.updateRequests.size(),1);
        result=request(account.localLicenseBrokerPath(),input);QVERIFY(!result.value("allowed").toBool());QVERIFY(!result.value("licenseToken").toString().isEmpty());
        QVERIFY(helper.write(frame({{"op","sync"}}))>0);helper.flush();QTRY_COMPARE(helper.state(),QLocalSocket::UnconnectedState);
    }
    void localIncrementalGrantIsBound() {
        AccountServer server;QVERIFY(server.server.listen(QHostAddress::LocalHost));MemorySessionStore tokenStore;
        AccountController account(server.url());auto* licenses=account.manager()->licenseManager();
        licenses->setTrustedKeys({{"fixture-owned-license",QByteArray::fromStdString(license_fixture::public_key())}});
        QVERIFY(licenses->setTokenStore(&tokenStore));QVERIFY(account.login("builder@example.com","FixtureOnly1!"));QTRY_VERIFY(account.signedIn());
        QVERIFY(licenses->ensure());QTRY_COMPARE(account.licensesCode(),QString("verified"));
        QTemporaryDir dir(brokerTemplate());QVERIFY(dir.isValid());QVERIFY(account.startLocalLicenseBroker(dir.path(),false));
        QJsonObject input{{"operation","update"},{"action","grant"},{"productId","congregation"},
            {"appId","com.iisacc.congregation.painter"},{"deviceId",account.manager()->deviceInfo().value("id").toString()},
            {"requestId","fa37a985-5c4d-48e7-8343-82cc7254536f"},{"platformKey","macos-arm64"},
            {"version","1.3.0"},{"deltaFrom","1.2.3"},{"deltaFormat","iiudlt1"}};
        QCOMPARE(request(account.localLicenseBrokerPath(),input).value("result").toObject().value("status").toString(),QString("release_unavailable"));
        QCOMPARE(server.updateRequests.size(),1);QCOMPARE(server.updateRequests.last().value("deltaFrom").toString(),QString("1.2.3"));
        QCOMPARE(server.updateRequests.last().value("deltaFormat").toString(),QString("iiudlt1"));
        auto application=input;application.insert("deltaFormat","iiapp1");
        QCOMPARE(request(account.localLicenseBrokerPath(),application).value("result").toObject().value("status").toString(),QString("release_unavailable"));
        QCOMPARE(server.updateRequests.last().value("deltaFormat").toString(),QString("iiapp1"));
        auto bundle=input;bundle.insert("platformKey","windows-x64");bundle.insert("deltaFormat","iibundle1");
        QCOMPARE(request(account.localLicenseBrokerPath(),bundle).value("result").toObject().value("status").toString(),QString("release_unavailable"));
        QCOMPARE(server.updateRequests.last().value("deltaFormat").toString(),QString("iibundle1"));
        QCOMPARE(server.updateRequests.last().value("releaseChannel").toString(),QString("bundle"));
        auto mismatch=bundle;mismatch.insert("releaseChannel","package");
        QCOMPARE(request(account.localLicenseBrokerPath(),mismatch).value("code").toString(),QString("invalid_update_delta"));
        mismatch=bundle;mismatch.insert("releaseChannel",true);
        QCOMPARE(request(account.localLicenseBrokerPath(),mismatch).value("code").toString(),QString("invalid_update_delta"));
        auto check=input;check.insert("action","check");check.remove("deltaFrom");check.remove("deltaFormat");
        check.insert("releaseChannel","bundle");
        QCOMPARE(request(account.localLicenseBrokerPath(),check).value("result").toObject().value("status").toString(),QString("release_unavailable"));
        QCOMPARE(server.updateRequests.last().value("releaseChannel").toString(),QString("bundle"));
        auto invalid=input;invalid.insert("deltaFormat","unknown");
        QCOMPARE(request(account.localLicenseBrokerPath(),invalid).value("code").toString(),QString("invalid_update_delta"));
        invalid=input;invalid.remove("deltaFormat");
        QCOMPARE(request(account.localLicenseBrokerPath(),invalid).value("code").toString(),QString("invalid_update_delta"));
        invalid=input;invalid.insert("deltaFrom","2147483648.2.3");
        QCOMPARE(request(account.localLicenseBrokerPath(),invalid).value("code").toString(),QString("invalid_update_delta"));
        invalid=input;invalid.insert("action","check");
        QCOMPARE(request(account.localLicenseBrokerPath(),invalid).value("code").toString(),QString("invalid_update_delta"));
        QCOMPARE(server.updateRequests.size(),4);
    }
    void rejectsSharedDirectory() {
        QTemporaryDir dir(QStringLiteral(SOCIETY_TEST_RESOURCES)+"/shared-broker-XXXXXX");QVERIFY(dir.isValid());
        QVERIFY(::chmod(QFile::encodeName(dir.path()).constData(),0755)==0);
        AccountController account;QVERIFY(!account.startLocalLicenseBroker(dir.path()));
        QVERIFY(::chmod(QFile::encodeName(dir.path()).constData(),0700)==0);
    }
};
QTEST_GUILESS_MAIN(LocalLicenseTests)
#include "tst_local_license.moc"
