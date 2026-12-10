#pragma once

#include <QObject>
#include <QPromise>
#include <QString>
#include <QThreadPool>
#include <QVariantMap>
#include <atomic>
#include <functional>
#include <memory>
class QFutureWatcherBase;

/// A completed worker reports installation only after direct publication and
/// local target verification succeed. Cancellation is separate from failure.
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

/// The worker and UI share only this atomic admission state. A successful
/// transition to publishing prevents a simultaneous cancellation from being
/// reported as successful after files have already been installed.
struct AppsInstallControl final {
    enum class State { cancellable, cancelled, publishing };
    std::atomic<State> state{State::cancellable};
};

/// Coordinates one explicitly requested first installation on a private worker.
/// The caller supplies validated release values; progress is delivered on the
/// owning UI thread. The host verifies and directly publishes an app image.
class AppInstallController final : public QObject {
    Q_OBJECT
public:
    enum class Stage { downloading, verifying, installing };
    Q_ENUM(Stage)
    using Task = std::function<AppsInstallOutcome(const QVariantMap &, QPromise<AppsInstallOutcome> &, AppsInstallControl &)>;
    explicit AppInstallController(QObject *parent = nullptr);
    /// Inject a worker for tests or another distribution provider. The task is
    /// copied into the worker and must not borrow shorter-lived state.
    explicit AppInstallController(Task task, QObject *parent = nullptr);
    /// Cancel an eligible transfer before waiting for the worker. Once direct
    /// publication starts it is allowed to finish to avoid a partial install.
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
    std::shared_ptr<AppsInstallControl> control_;
};
