#include "Society/Updates/SocietyUpdateController.h"
#include <iiNetwork/Wire.h>
#include <QtTest>

using namespace iisacc::updates::native;

// An injected feed captures each request without using the account service.
class UpdateFeedFixture final : public UpdateFeed, public ApplicationDeltaUpdateFeed {
public:
    Completion pending;
    std::string product, platform, current;
    std::string deltaTarget, deltaBase;
    int checks = 0, grants = 0, deltaGrants = 0;
    void check(std::string p, std::string platformKey, std::string version, Completion done) override {
        ++checks; product = std::move(p); platform = std::move(platformKey);
        current = std::move(version); pending = std::move(done);
    }
    void grant(std::string, std::string, std::string, std::string, Completion) override { ++grants; }
    void grantApplicationDelta(std::string, std::string, std::string target, std::string base,
                               std::string, Completion done) override {
        ++deltaGrants; deltaTarget = std::move(target); deltaBase = std::move(base); pending = std::move(done);
    }
    void cancel() noexcept override { pending = {}; }
    void finish(const std::string &status, const std::string &version, const std::string &identity = "society") {
        using namespace ii::network::wire;
        auto done = std::move(pending);
        done(json(Value(Object{{"status", Value(status)}, {"productId", Value(identity)},
                               {"platformKey", Value(platform)}, {"version", Value(version)}})), {});
    }
};

// A legacy package installer must not receive an application-delta request.
class PackageCoordinatorFixture final : public InstallationCoordinator {
public:
    int calls = 0;
    ScheduleOutcome schedule(const VerifiedInstall &, std::string &) noexcept override {
        ++calls; return ScheduleOutcome::Accepted;
    }
};

class SocietyUpdateTest final : public QObject {
    Q_OBJECT
private slots:
    void manualCheckDoesNotDownloadAndDoesNotInventCoordinator() {
        using Command = SocietyUpdateController::Command;
        ii::runtime::EventLoop loop;
        UpdateFeedFixture feed;
        PackageCoordinatorFixture coordinator;
        SocietyUpdateController model(loop, feed, &coordinator, QStringLiteral("0.1.0"), nullptr,
                                      std::filesystem::temp_directory_path());
        QVERIFY(model.execute(Command::Check));
        QCOMPARE(model.checking(), true);
        QVERIFY(!model.execute(Command::Check));
        QCOMPARE(feed.checks, 1);
        QCOMPARE(feed.product, std::string("society"));
        QCOMPARE(feed.current, std::string("0.1.0"));
        QCOMPARE(feed.grants, 0);
        feed.finish("available", "0.2.0");
        QVERIFY(model.available());
        QCOMPARE(model.latestVersion(), QStringLiteral("0.2.0"));
        QVERIFY(model.canPrepare());
        QVERIFY(!model.canUpdate());
        QVERIFY(!model.execute(Command::Install));
        QCOMPARE(feed.grants, 0);
        QCOMPARE(coordinator.calls, 0);
    }
    void versionAndIdentityAreValidatedByTheManager() {
        using Command = SocietyUpdateController::Command;
        ii::runtime::EventLoop loop;
        UpdateFeedFixture feed;
        SocietyUpdateController model(loop, feed, nullptr, QStringLiteral("0.1.0"), nullptr,
                                      std::filesystem::temp_directory_path());
        QVERIFY(model.execute(Command::Check));
        feed.finish("up_to_date", "0.1.0");
        QVERIFY(!model.checking());
        QVERIFY(!model.available());
        QVERIFY(model.statusText().contains(QStringLiteral("up to date"), Qt::CaseInsensitive));
        QVERIFY(model.execute(Command::Check));
        feed.finish("available", "0.2.0", "dreamscapes");
        QVERIFY(!model.available());
        QVERIFY(model.statusText().contains(QStringLiteral("unable"), Qt::CaseInsensitive));
    }
    void preparationIsExplicitAndCanBeCancelledBeforeAnyDownload() {
        using Command = SocietyUpdateController::Command;
        ii::runtime::EventLoop loop;
        UpdateFeedFixture feed;
        SocietyUpdateController model(loop, feed, nullptr, QStringLiteral("0.1.0"), nullptr,
                                      std::filesystem::temp_directory_path());
        QVERIFY(model.execute(Command::Check)); feed.finish("available", "0.2.0");
        QCOMPARE(feed.grants, 0);
        QVERIFY(model.execute(Command::Prepare));
        QCOMPARE(feed.grants, 0);
        QCOMPARE(feed.deltaGrants, 1);
        QCOMPARE(feed.deltaBase, std::string("0.1.0"));
        QCOMPARE(feed.deltaTarget, std::string("0.2.0"));
        QVERIFY(model.busy());
        QVERIFY(model.statusText().contains(QStringLiteral("Preparing"), Qt::CaseInsensitive));
        QVERIFY(!model.execute(Command::Prepare));
        QVERIFY(model.execute(Command::Cancel));
        QVERIFY(!model.busy());
        QVERIFY(model.available());
        QVERIFY(model.statusText().contains(QStringLiteral("cancelled"), Qt::CaseInsensitive));
    }
};
QTEST_GUILESS_MAIN(SocietyUpdateTest)
#include "tst_societyupdate.moc"
