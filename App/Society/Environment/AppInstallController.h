#pragma once

#include <QObject>
#include <QPromise>
#include <QString>
#include <QThreadPool>
#include <QVariantMap>
#include <functional>
class QFutureWatcherBase;

/// A completed worker reports installation only after the package engine and
/// local target observation succeed. Cancellation is separate from failure.
struct AppsInstallOutcome final {
    QString message;
    bool installed = false;
    bool cancelled = false;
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
/// owning UI thread. The OS owns authorization and package execution; the host
/// confirms the resulting app before reporting completion.
class AppInstallController final : public QObject {
    Q_OBJECT
public:
    enum class Stage { downloading, verifying, installing };
    Q_ENUM(Stage)
    using Task = std::function<AppsInstallOutcome(const QVariantMap &, QPromise<AppsInstallOutcome> &)>;
    explicit AppInstallController(QObject *parent = nullptr);
    /// Inject a worker for tests or another distribution provider. The task is
    /// copied into the worker and must not borrow shorter-lived state.
    explicit AppInstallController(Task task, QObject *parent = nullptr);
    /// Cancel an eligible transfer before waiting for the worker. Once package
    /// execution starts it is allowed to finish to avoid a partial install.
    ~AppInstallController() override;
    /// Apply one request on the owning thread. Start fails on contention;
    /// cancellation is cooperative and completes asynchronously.
    [[nodiscard]] bool execute(const AppsInstallCommand &command);
signals:
    void activityChanged(const QString &description, bool busy);
    void operationFinished();
    void stageChanged(AppInstallController::Stage stage, int percent, const QString &description);
    void completed(const QString &description, bool installed, bool cancelled);
private:
    Task task_;
    QThreadPool pool_;
    QFutureWatcherBase *watcher_ = nullptr;
    bool busy_ = false;
    bool cancelAllowed_ = false;
};
