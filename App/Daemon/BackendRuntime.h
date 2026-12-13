#pragma once

#include <QObject>
#include <QUrl>
#include <memory>

class AccountController;
class AccountDriveRegistration;
class AccountRecordWatcher;
class NetworkDriveController;
class DevicePairing;
class ModelBackendServer;
class SyncOwnership;
class SystemDriveCoordinator;
class QJsonObject;

struct BackendOptions {
    QString directory;
    QString container;
    QString statusFile;
    QString loginFile;
    QUrl accountUrl;
    QUrl server;
    QString brokerDirectory;
    bool sync = false;
    bool localApi = false;
};

// Lives entirely in its own event-loop thread. Container I/O and network
// ownership cannot prevent the independently hosted license broker from
// answering local applications.
class BackendRuntime final : public QObject {
    Q_OBJECT
public:
    explicit BackendRuntime(BackendOptions options);
    ~BackendRuntime() override;
public slots:
    void start();
signals:
    void fatalError(const QString &message);
    void deliveryDirectorySelected(const QString &directory);
    void localApiAvailable(const QString &brokerDirectory);
private:
    void selectRuntime();
    void updateNetwork(bool owned);
    QJsonObject storageNetworkSnapshot() const;
    QJsonObject storageNetworkCommand(const QJsonObject &request);
    void publishStatus();
    BackendOptions m_options;
    ModelBackendServer *m_models = nullptr;
    SystemDriveCoordinator *m_systemDrive = nullptr;
    std::unique_ptr<AccountController> m_account;
    std::unique_ptr<AccountDriveRegistration> m_accountDrive;
    std::unique_ptr<AccountRecordWatcher> m_accountRecord;
    std::unique_ptr<NetworkDriveController> m_network;
    std::unique_ptr<DevicePairing> m_pairing;
    std::unique_ptr<SyncOwnership> m_ownership;
    int m_networkPageOffset=0;
};
