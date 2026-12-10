#include "Society/Environment/AppInstallController.h"

#include <iiGUI/Host.h>
#include <QCoreApplication>
#include <QSignalSpy>
#include <QTest>
#include <QThread>
#include <atomic>
#include <chrono>
#include <thread>

class AppsInstallerControllerTest final : public QObject {
    Q_OBJECT
private slots:
    void successfulHandoffDoesNotClaimInstallation() {
        AppInstallController controller([](const QVariantMap &, QPromise<AppsInstallOutcome> &promise, AppsInstallControl &) {
            promise.setProgressValueAndText(100, QStringLiteral("Verifying"));
            return AppsInstallOutcome{QStringLiteral("Installer opened"), true};
        });
        QSignalSpy completed(&controller, &AppInstallController::completed);
        QVERIFY(controller.execute({.kind = AppsInstallCommand::Kind::start}));
        QTRY_COMPARE_WITH_TIMEOUT(completed.size(), 1, 5000);
        const auto result = completed.takeFirst();
        QCOMPARE(result.at(0).toString(), QStringLiteral("Installer opened"));
        QVERIFY(result.at(1).toBool());
        QVERIFY(!result.at(2).toBool());
    }

    void cancellationIsReportedWithoutHandoff() {
        std::atomic<bool> entered{false};
        AppInstallController controller([&entered](const QVariantMap &, QPromise<AppsInstallOutcome> &promise, AppsInstallControl &) {
            entered.store(true);
            while (!promise.isCanceled()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
            return AppsInstallOutcome{QStringLiteral("Cancelled"), false};
        });
        QSignalSpy completed(&controller, &AppInstallController::completed);
        QVERIFY(!controller.execute({.kind = AppsInstallCommand::Kind::cancel}));
        QVERIFY(controller.execute({.kind = AppsInstallCommand::Kind::start}));
        QTRY_VERIFY_WITH_TIMEOUT(entered.load(), 5000);
        QVERIFY(!controller.execute({.kind = AppsInstallCommand::Kind::start}));
        QVERIFY(controller.execute({.kind = AppsInstallCommand::Kind::cancel}));
        QTRY_COMPARE_WITH_TIMEOUT(completed.size(), 1, 5000);
        const auto result = completed.takeFirst();
        QVERIFY(!result.at(1).toBool());
        QVERIFY(result.at(2).toBool());
    }

    void managedInstallationCannotBeCancelledMidOperation() {
        std::atomic<bool> release{false};
        AppInstallController controller([&release](const QVariantMap &, QPromise<AppsInstallOutcome> &promise, AppsInstallControl &control) {
            control.state.store(AppsInstallControl::State::publishing);
            promise.setProgressRange(0, 101);
            promise.setProgressValueAndText(101, QStringLiteral("Installing"));
            while (!release.load()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
            return AppsInstallOutcome{QStringLiteral("Installed"), true};
        });
        struct ReleaseOnExit final {
            std::atomic<bool> &release;
            ~ReleaseOnExit() { release.store(true); }
        } guard{release};
        qRegisterMetaType<AppInstallController::Stage>();
        QSignalSpy stages(&controller, &AppInstallController::stageChanged);
        QSignalSpy completed(&controller, &AppInstallController::completed);
        QVERIFY(controller.execute({.kind = AppsInstallCommand::Kind::start}));
        const auto installing = [&] {
            for (const auto &entry : stages)
                if (qvariant_cast<AppInstallController::Stage>(entry.at(0)) == AppInstallController::Stage::installing) return true;
            return false;
        };
        QTRY_VERIFY_WITH_TIMEOUT(installing(), 5000);
        QVERIFY(!controller.execute({.kind = AppsInstallCommand::Kind::cancel}));
        release.store(true);
        QTRY_COMPARE_WITH_TIMEOUT(completed.size(), 1, 5000);
        QVERIFY(completed.at(0).at(1).toBool());
        QVERIFY(!completed.at(0).at(2).toBool());
    }

    void cancellationCannotRacePublicationBeforeProgressReachesUi() {
        std::atomic<bool> entered{false};
        std::atomic<bool> release{false};
        AppInstallController controller([&](const QVariantMap &, QPromise<AppsInstallOutcome> &, AppsInstallControl &control) {
            control.state.store(AppsInstallControl::State::publishing);
            entered.store(true);
            while (!release.load()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
            return AppsInstallOutcome{QStringLiteral("Installed"), true};
        });
        struct ReleaseOnExit final { std::atomic<bool> &value; ~ReleaseOnExit() { value.store(true); } } guard{release};
        QSignalSpy completed(&controller, &AppInstallController::completed);
        QVERIFY(controller.execute({.kind = AppsInstallCommand::Kind::start}));
        QTRY_VERIFY_WITH_TIMEOUT(entered.load(), 5000);
        QVERIFY(!controller.execute({.kind = AppsInstallCommand::Kind::cancel}));
        release.store(true);
        QTRY_COMPARE_WITH_TIMEOUT(completed.size(), 1, 5000);
        QVERIFY(completed.at(0).at(1).toBool());
        QVERIFY(!completed.at(0).at(2).toBool());
    }

    void cancelledAuthorizationIsReportedAsCancellation() {
        AppInstallController controller([](const QVariantMap &, QPromise<AppsInstallOutcome> &, AppsInstallControl &) {
            return AppsInstallOutcome{QStringLiteral("Authorization cancelled"), false, true};
        });
        QSignalSpy completed(&controller, &AppInstallController::completed);
        QVERIFY(controller.execute({.kind = AppsInstallCommand::Kind::start}));
        QTRY_COMPARE_WITH_TIMEOUT(completed.size(), 1, 5000);
        QVERIFY(!completed.at(0).at(1).toBool());
        QVERIFY(completed.at(0).at(2).toBool());
    }

    void workerCompletionCanPostToClosedUiExecutor() {
        // The real app sends an install result from its Qt worker to iiGUI.
        // A stopped endpoint exercises the same return ABI without a window,
        // network request, operating-system installer or product launch.
        std::atomic<bool> completed{false};
        std::atomic<bool> stopped{false};
        QThread thread;
        struct ThreadGuard final {
            QThread &thread;
            ~ThreadGuard() { thread.quit(); thread.wait(); }
        } guard{thread};
        auto *worker = new QObject;
        worker->moveToThread(&thread);
        QObject::connect(&thread, &QThread::finished, worker, &QObject::deleteLater);
        QObject::connect(&thread, &QThread::started, worker, [worker, &completed, &stopped] {
            auto *controller = new AppInstallController(
                [](const QVariantMap &, QPromise<AppsInstallOutcome> &, AppsInstallControl &) {
                    return AppsInstallOutcome{QStringLiteral("A simulated installation failure with a long message"), false};
                }, worker);
            QObject::connect(controller, &AppInstallController::completed, worker,
                [&completed, &stopped](const QString &message, bool, bool) {
                    ii::gui::UiExecutor executor;
                    auto text = message.toStdString();
                    const auto submission = executor.post([text] { (void)text; });
                    stopped.store(submission.error == ii::runtime::SubmitError::stopped);
                    completed.store(true);
                });
            (void)controller->execute({.kind = AppsInstallCommand::Kind::start});
        });
        thread.start();
        QTRY_VERIFY_WITH_TIMEOUT(completed.load(), 15000);
        QVERIFY(stopped.load());
    }
};

QTEST_GUILESS_MAIN(AppsInstallerControllerTest)
#include "tst_apps_installer_controller.moc"
