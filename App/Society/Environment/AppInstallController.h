#pragma once

#include <QObject>
#include <QPromise>
#include <QString>
#include <QThreadPool>
#include <QVariantMap>
#include <functional>
class QFutureWatcherBase;

/// A completed worker reports only whether the operating-system installer was
/// opened. This is not an observation that the product is installed.
struct AppsInstallOutcome final {
    QString message;
    bool handedOff = false;
};

/// One externally orchestrated start or cooperative cancellation request.
/// Release values are copied into the worker only for a start request.
struct AppsInstallCommand final {
    enum class Kind { start, cancel };
    Kind kind = Kind::start;
    QVariantMap release;
};

/// Coordinates one explicitly requested first installation on a private worker.
/// The caller supplies validated release values; progress is delivered on the
/// owning UI thread. The operating-system installer owns authorization and the
/// installation itself, so a successful handoff never asserts completion.
class AppInstallController final : public QObject {
    Q_OBJECT
public:
    enum class Stage { downloading, verifying, handingOff };
    Q_ENUM(Stage)
    using Task = std::function<AppsInstallOutcome(const QVariantMap &, QPromise<AppsInstallOutcome> &)>;
    explicit AppInstallController(QObject *parent = nullptr);
    /// Inject a worker for tests or another distribution provider. The task is
    /// copied into the worker and must not borrow shorter-lived state.
    explicit AppInstallController(Task task, QObject *parent = nullptr);
    /// Cancel pending work before waiting for its bounded I/O/verification steps.
    ~AppInstallController() override;
    /// Apply one request on the owning thread. Start fails on contention;
    /// cancellation is cooperative and completes asynchronously.
    [[nodiscard]] bool execute(const AppsInstallCommand &command);
signals:
    void activityChanged(const QString &description, bool busy);
    void handoffFinished();
    void stageChanged(AppInstallController::Stage stage, int percent, const QString &description);
    void completed(const QString &description, bool handedOff, bool cancelled);
private:
    Task task_;
    QThreadPool pool_;
    QFutureWatcherBase *watcher_ = nullptr;
    bool busy_ = false;
};
