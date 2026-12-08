#pragma once

#include <iiUpdateManager/NativeUpdateManager.h>
#include <QObject>
#include <QString>
#include <filesystem>

/// Presentation state for an explicitly requested Society update check.
/// The caller owns the event loop, feed, and optional legacy coordinator
/// until this controller is destroyed. An explicit application path overrides
/// discovery for tests and embedding. All callbacks run on the UI thread;
/// construction performs no I/O or installation.
class SocietyUpdateController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool checking READ checking NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool canPrepare READ canPrepare NOTIFY changed)
    Q_PROPERTY(bool canCancel READ canCancel NOTIFY changed)
    Q_PROPERTY(bool canUpdate READ canUpdate NOTIFY changed)
    Q_PROPERTY(QString latestVersion READ latestVersion NOTIFY changed)
    Q_PROPERTY(QString preparedPath READ preparedPath NOTIFY changed)
    Q_PROPERTY(QString statusText READ statusText NOTIFY changed)
public:
    enum class Command { Check, Prepare, Install, Cancel };
    Q_ENUM(Command)
    SocietyUpdateController(ii::runtime::EventLoop &loop,
                            iisacc::updates::native::UpdateFeed &feed,
                            iisacc::updates::native::InstallationCoordinator *coordinator,
                            const QString &currentVersion, QObject *parent = nullptr,
                            std::filesystem::path installedApplication = {});
    /// Cancel outstanding feed and download callbacks before releasing state.
    ~SocietyUpdateController() override;

    [[nodiscard]] bool checking() const noexcept { return checking_; }
    [[nodiscard]] bool busy() const noexcept { return busy_; }
    [[nodiscard]] bool available() const noexcept { return available_; }
    [[nodiscard]] bool canPrepare() const noexcept {
        return available_ && !busy_ && installedApplication_.is_absolute() &&
            dynamic_cast<iisacc::updates::native::ApplicationDeltaUpdateFeed *>(&feed_);
    }
    [[nodiscard]] bool canCancel() const noexcept { return busy_ && !checking_; }
    // A package coordinator cannot apply an application-tree delta. Do not
    // advertise installation until an independent tree coordinator is wired.
    [[nodiscard]] bool canUpdate() const noexcept { return false; }
    [[nodiscard]] QString latestVersion() const { return latestVersion_; }
    [[nodiscard]] QString preparedPath() const { return preparedPath_; }
    [[nodiscard]] QString statusText() const { return statusText_; }
    /// Execute one explicit command. Duplicate operations are rejected; a
    /// scheduled handoff cannot be cancelled through this presentation model.
    Q_INVOKABLE bool execute(Command command);

signals:
    void changed();

private:
    iisacc::updates::native::UpdateFeed &feed_;
    std::filesystem::path installedApplication_;
    iisacc::updates::native::UpdateManager manager_;
    bool checking_ = false;
    bool busy_ = false;
    bool available_ = false;
    QString latestVersion_;
    QString preparedPath_;
    QString statusText_;
};
