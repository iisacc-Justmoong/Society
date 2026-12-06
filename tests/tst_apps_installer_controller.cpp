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
        AppInstallController controller([](const QVariantMap &, QPromise<AppsInstallOutcome> &promise) {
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
        AppInstallController controller([&entered](const QVariantMap &, QPromise<AppsInstallOutcome> &promise) {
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
                [](const QVariantMap &, QPromise<AppsInstallOutcome> &) {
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
