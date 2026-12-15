#include "BackendRuntime.h"
#include "AccountDriveRegistration.h"
#include "AccountRecordWatcher.h"
#include "ModelBackendServer.h"
#include "SystemDriveCoordinator.h"
#include "Society/Account/AccountController.h"
#include "Society/Network/NetworkDriveController.h"
#include "Society/Network/DevicePairing.h"
#include "Society/Drive/StorageNavigation.h"
#include "Society/Services/SyncOwnership.h"
#include "Shared/LocalBackendPeer.h"
#include <iiFileProvider>
#include <iiSocietyContainer>
#include <iiSocietyHelper/GroupSessionStore.h>
#include <QCoreApplication>
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QDir>
#include <QPointer>
#include <QTimer>
#include <QThread>
#include <utility>
#if defined(Q_OS_UNIX)
#include <unistd.h>
#endif

BackendRuntime::BackendRuntime(BackendOptions options) : m_options(std::move(options)) {}
BackendRuntime::~BackendRuntime()
{
    m_ownership.reset();
    m_pairing.reset();
    m_network.reset();
    m_accountRecord.reset();
    m_accountDrive.reset();
    m_account.clear();
    m_ownedAccount.reset();
}

bool BackendRuntime::useClientAccount(AccountController *account)
{
    if (m_started || !m_options.clientOnly || !account || account->thread()!=thread()
        || thread()!=QThread::currentThread()) return false;
    m_externalAccountRequested=true;
    m_externalAccount=account;
    return true;
}

void BackendRuntime::setApplicationState(Qt::ApplicationState state)
{
    if (!m_options.clientOnly || thread()!=QThread::currentThread()) return;
    m_clientApplicationState=state;
    if (m_network) m_network->setApplicationState(state);
}

#if defined(Q_OS_UNIX)
bool BackendRuntime::adoptInProcessSocket(int descriptor)
{
    if (m_options.inProcessApi && m_models && thread()==QThread::currentThread())
        return m_models->adoptInProcessSocket(descriptor);
    if (descriptor>=0) ::close(descriptor);
    return false;
}
#endif

void BackendRuntime::start()
{
    if (m_started) return;
    m_started=true;
    if (m_options.localApi || m_options.inProcessApi) {
        ModelBackendServer::UiPeerVerifier verifier;
        if (m_options.inProcessApi) verifier=[](QLocalSocket *socket) {
            return societyBackendPeerPid(socket)==QCoreApplication::applicationPid();
        };
        m_models = new ModelBackendServer(this,std::move(verifier));
    }
#if defined(Q_OS_MACOS) || defined(Q_OS_WIN) || (defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID))
    if (m_options.sync && qEnvironmentVariableIntValue("SOCIETY_DISABLE_NATIVE_DRIVE") != 1) {
#if defined(Q_OS_MACOS) && defined(SOCIETY_NATIVE_DRIVE_APP)
        const auto host = QString::fromUtf8(SOCIETY_NATIVE_DRIVE_APP);
        auto request = macSystemDriveRequest(host, this);
#elif defined(SOCIETY_MOUNT_EXECUTABLE)
        auto request = desktopSystemDriveRequest(QString::fromUtf8(SOCIETY_MOUNT_EXECUTABLE), this);
#else
        SystemDriveCoordinator::Request request = [](const QString &, SystemDriveCoordinator::Completion done) {
            done({}, QObject::tr("The Society filesystem host is unavailable."));
        };
#endif
        m_systemDrive = new SystemDriveCoordinator(std::move(request), isMountedSocietyFilesystem, this);
        connect(m_systemDrive, &SystemDriveCoordinator::changed, this, [this] {
            if (m_models) m_models->setSystemDriveState(m_systemDrive->state());
            if (!m_systemDrive->errorString().isEmpty())
                qWarning() << "Society system drive:" << m_systemDrive->errorString();
        });
        if (m_models) connect(m_models, &ModelBackendServer::systemDriveConnectRequested,
                              m_systemDrive, &SystemDriveCoordinator::check);
    }
#endif
    const auto registerMaintenance = [this] {
        iiSocietyContainer::SharedStorage::open(m_options.container, nullptr, true);
    };
    registerMaintenance();
    auto *maintenance = new QTimer(this);
    connect(maintenance, &QTimer::timeout, this, registerMaintenance);
    maintenance->start(5 * 60 * 1000);

    if (m_options.sync) {
        const auto selected = iiSocietyContainer::SharedStorage::open(m_options.container, nullptr, true);
        m_ownership = std::make_unique<SyncOwnership>(selected ? selected->runtimePath(QStringLiteral("sync")) : QString(), false);
        connect(m_ownership.get(), &SyncOwnership::ownershipChanged, this, &BackendRuntime::updateNetwork);
        if (!m_options.directory.isEmpty() && !m_ownership->start())
            qWarning() << "Society background synchronization:" << m_ownership->errorString();
    }
    auto *selection = new QTimer(this);
    connect(selection, &QTimer::timeout, this, &BackendRuntime::selectRuntime);
    selection->start(1000);
    selectRuntime();
    if (m_models && m_options.localApi) {
        const auto listen = [this] {
            if (m_models->listen(m_options.brokerDirectory))
                emit localApiAvailable(m_options.brokerDirectory);
            else
                qWarning() << "Society backend local channel is unavailable.";
        };
        listen();
        auto *retry = new QTimer(this);
        connect(retry, &QTimer::timeout, this, listen);
        retry->start(3000);
    }
    if (!m_options.statusFile.isEmpty()) {
        auto *status = new QTimer(this);
        connect(status, &QTimer::timeout, this, &BackendRuntime::publishStatus);
        status->start(250);
    }
}

void BackendRuntime::selectRuntime()
{
    const auto selected = iiSocietyContainer::SharedStorage::open(m_options.container, nullptr, true);
    if (m_models) m_models->selectContainer(selected ? selected->drive().rootPath() : QString());
#if defined(Q_OS_MACOS) || defined(Q_OS_WIN) || (defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID))
    if (m_systemDrive) m_systemDrive->setSelection(selected ? selected->drive().rootPath() : QString(),
                                                   selected ? selected->drive().identifier() : QString(),
                                                   selected && selected->drive().isReady());
#endif
    if (!m_options.directory.isEmpty()) return;
    const auto helper = selected ? selected->runtimePath(QStringLiteral("helpers/v1")) : QString();
    emit deliveryDirectorySelected(helper);
    if (m_ownership) m_ownership->setDirectory(selected ? selected->runtimePath(QStringLiteral("sync")) : QString());
}

void BackendRuntime::updateNetwork(bool owned)
{
    if (m_models) m_models->setStorageNetwork({},{});
    // An injected account can survive multiple ownership changes. Disconnect
    // the old projection before attaching the replacement network controller.
    if (m_models && m_account) disconnect(m_account.data(),nullptr,m_models,nullptr);
    m_networkPageOffset=0;
    m_pairing.reset();
    // A replacement owner may start as soon as this callback returns. Drain
    // the old replica and its lease before SyncOwnership releases its lock.
    if (m_network) m_network->setRuntimeEnabled(false);
    m_network.reset();
    m_accountRecord.reset();
    m_accountDrive.reset();
    m_account.clear();
    m_ownedAccount.reset();
    if (!owned) return;
    const auto selected = iiSocietyContainer::SharedStorage::open(m_options.container, nullptr, true);
    const auto path = selected ? selected->drive().rootPath() : m_ownership->storedContainer();
    if (path.isEmpty() || !iiSocietyContainer::SharedStorage::open(path, nullptr, true)) return;
    if (m_externalAccountRequested) {
        if (!m_externalAccount) return;
        m_account=m_externalAccount;
    } else if (!m_options.loginFile.isEmpty()) {
        m_ownedAccount = std::make_unique<AccountController>(m_options.accountUrl);
        m_account=m_ownedAccount.get();
    } else if (qEnvironmentVariableIntValue("SOCIETY_DISABLE_SESSION_RESTORE") == 1) {
        m_ownedAccount = std::make_unique<AccountController>();
        m_account=m_ownedAccount.get();
    } else {
        // The window and daemon use independent account objects but the same
        // encrypted record. Retire the transport whenever that record changes
        // so a later login, account switch or logout reaches the daemon too.
        auto *store = GroupSessionStore::create();
        const QUrl origin(qEnvironmentVariable("SOCIETY_ACCOUNT_URL", "https://iisacc.com"));
        m_ownedAccount = std::make_unique<AccountController>(origin, store, nullptr);
        m_account=m_ownedAccount.get();
        store->setParent(m_account.data());
        const auto key = m_account->manager()->sessionStorageKey();
        m_accountRecord = std::make_unique<AccountRecordWatcher>(store->directory(),
            [store, key] { return store->recordRevision(key); }, nullptr,
            [store, key](const QByteArray &revision) { return store->ownsRecordRevision(key, revision); });
        const QPointer<AccountRecordWatcher> record = m_accountRecord.get();
        connect(record.data(), &AccountRecordWatcher::revisionChanged, this, [this, record] {
            if (!record) return;
            if (m_network) m_network->setRuntimeEnabled(false);
            // Do not destroy the watcher from inside its own directory event.
            if (record) (void)scheduleAccountRecordReload(this, record.data(),
                [this] { return m_accountRecord.get(); },
                [this] { if (m_ownership && m_ownership->owned()) updateNetwork(true); });
        });
    }
    m_network = std::make_unique<NetworkDriveController>();
    if (m_options.clientOnly && m_network->hostModeAvailable()) {
        m_network.reset();
        return;
    }
    if (!m_options.clientOnly) m_accountDrive = std::make_unique<AccountDriveRegistration>(m_account->manager(), [this, path] {
        if (!m_ownership || !m_ownership->owned()) return QString{};
        const auto current = iiSocietyContainer::SharedStorage::open(m_options.container, nullptr, true);
        const auto selectedPath = current ? current->drive().rootPath() : QString{};
        const auto rememberedPath = current ? QString{} : m_ownership->storedContainer();
        // The account may only publish the same container as this network
        // owner, including the already-validated remembered-path fallback.
        return accountHostRegistrationPath(path, selectedPath, rememberedPath);
    });
    if (!m_options.clientOnly) m_network->setDesktopAccountReplicaEnabled(true);
    m_network->setContainerPath(path);
    m_network->setAccountSession(m_account.data());
    if (m_options.clientOnly) m_network->setApplicationState(m_clientApplicationState);
    m_pairing=std::make_unique<DevicePairing>();
    m_pairing->setNetwork(m_network.get());
    if (m_models) {
        const auto publish=[this] { if (m_models) m_models->publishStorageNetwork(); };
        connect(m_network.get(),&NetworkDriveController::hostsChanged,m_models,publish);
        connect(m_network.get(),&NetworkDriveController::discoveryChanged,m_models,publish);
        connect(m_network.get(),&NetworkDriveController::entriesChanged,m_models,publish);
        connect(m_network.get(),&NetworkDriveController::stateChanged,m_models,publish);
        connect(m_account.data(),&AccountController::changed,m_models,publish);
        connect(m_account.data(),&AccountController::rememberedDevicesChanged,m_models,publish);
        connect(m_pairing.get(),&DevicePairing::changed,m_models,publish);
        connect(m_network.get(),&NetworkDriveController::configurationChanged,m_models,publish);
        m_models->setStorageNetwork([this]{return storageNetworkSnapshot();},
                                    [this](const auto &request){return storageNetworkCommand(request);});
    }
    if (!m_options.server.isEmpty()) {
        m_network->setRelayUrl(m_options.server);
        const auto configured = std::make_shared<bool>(false);
        const auto configure = [this, configured] {
            if (!*configured && m_account && m_network && m_account->signedIn() && !m_account->busy())
                *configured = m_network->configureServer(m_options.server);
        };
        connect(m_account.data(), &AccountController::changed, m_network.get(), configure, Qt::QueuedConnection);
        connect(m_account.data(), &AccountController::pairingStateRestored, m_network.get(), configure, Qt::QueuedConnection);
    }
    if (!m_options.loginFile.isEmpty()) {
        iiFileProvider::FileDevice file(m_options.loginFile);
        const auto forbidden = iiFileProvider::FileDevice::ReadGroup | iiFileProvider::FileDevice::WriteGroup
            | iiFileProvider::FileDevice::ExeGroup | iiFileProvider::FileDevice::ReadOther
            | iiFileProvider::FileDevice::WriteOther | iiFileProvider::FileDevice::ExeOther;
        if (QFileInfo(m_options.loginFile).isSymLink() || !file.open(QIODevice::ReadOnly) || file.size() > 16384 || (file.permissions() & forbidden)) {
            qWarning() << "Society headless account login file is unavailable.";
            return;
        }
        const auto login = QJsonDocument::fromJson(file.readAll()).object();
        if (!m_account->login(login.value("email").toString(), login.value("password").toString()))
            qWarning() << "Society headless account login could not start.";
    }
}

QJsonObject BackendRuntime::storageNetworkSnapshot() const {
    if (!m_network || !m_account) return {};
    StorageNavigation navigation;
    navigation.replaceDevices(m_account->signedIn()?m_account->userId():QString(),
        m_account->manager()->deviceInfo().value("id").toString(),m_account->rememberedDevices(),
        m_network->nearbyDevices(),m_network->hosts());
    QJsonArray devices;
    for (const auto &value:navigation.devices()) {
        if (devices.size()>=64) break;
        const auto row=value.toMap();
        const auto id=row.value("id").toString(),name=row.value("name").toString(),peer=row.value("peerId").toString();
        if (id.size()>256 || name.size()>256 || peer.size()>256) continue;
        devices.append(QJsonObject{{"id",id},{"name",name},{"icon",row.value("icon").toString()},
                                   {"status",row.value("status").toString()},{"peer",peer}});
    }
    QJsonArray entries;
    const auto all=m_network->entries();
    const int offset=all.isEmpty()?0:std::min(m_networkPageOffset,int((all.size()-1)/256)*256);
    for (int i=offset;i<all.size() && i<offset+256;++i) {
        const auto &value=all[i];
        const auto row=value.toMap(); const auto name=row.value("name").toString();
        if (name.isEmpty() || name.size()>256 || name.contains('/') || name.contains('\\')) continue;
        entries.append(QJsonObject{{"name",name},{"directory",row.value("directory").toBool()},
                                   {"size",row.value("size").toString()}});
    }
    QJsonArray nearby;
    for (const auto &value:m_network->nearbyDevices()) {
        if (nearby.size()>=64) break;
        const auto row=value.toMap(); const auto id=row.value("id").toString(),name=row.value("name").toString();
        if (id.isEmpty() || id.size()>256 || name.isEmpty() || name.size()>256) continue;
        nearby.append(QJsonObject{{"id",id},{"name",name},{"kind",row.value("kind").toString()},
                                  {"connected",row.value("connected").toBool()}});
    }
    const auto qr=m_pairing?m_pairing->qrText():QString();
    const QJsonObject pairing{{"phase",m_pairing?m_pairing->phase():QString()},
        {"message",m_pairing?m_pairing->message():QString()},
        {"verification",m_pairing?m_pairing->verificationCode():QString()},
        {"canConfirm",m_pairing && m_pairing->canConfirm()},
        {"seconds",m_pairing?m_pairing->secondsRemaining():0},{"qr",qr.size()<=8192?qr:QString()}};
    return {{"container",m_network->containerPath()},{"devices",devices},{"entries",entries},{"nearby",nearby},
            {"host",m_network->currentHost()},{"path",m_network->currentPath()},
            {"cursor",m_network->nextCursor()},{"busy",m_network->busy()},
            {"offset",offset},{"total",int(all.size())},{"status",m_network->status()},
            {"signedIn",m_network->signedIn()},{"relay",m_network->relayUrl().toString()},
            {"pairing",pairing}};
}

QJsonObject BackendRuntime::storageNetworkCommand(const QJsonObject &request) {
    const auto error=[](const QString &value){return QJsonObject{{"accepted",false},{"error",value}};};
    if (!m_network || QDir::cleanPath(request.value("container").toString())!=QDir::cleanPath(m_network->containerPath()))
        return error(tr("The selected device connection is unavailable."));
    const auto operation=request.value("op").toString();
    if (operation=="storageNetworkSync") {
        if (!m_network->signedIn()) return error(tr("Sign in to synchronize devices."));
        m_network->resumeAutomaticPairing(); m_network->synchronizeNow(); return {{"accepted",true}};
    }
    if (operation=="storageNetworkServer") {
        const auto address=request.value("address").toString();
        if (address.size()>2048 || !m_network->configureServer(QUrl(address))) return error(m_network->status());
        return {{"accepted",true}};
    }
    if (operation.startsWith("storageNetworkPair")) {
        if (!m_pairing) return error(tr("Device pairing is unavailable."));
        if (operation=="storageNetworkPairStart") m_pairing->showHostQr();
        else if (operation=="storageNetworkPairAccept") m_pairing->acceptInvitation();
        else if (operation=="storageNetworkPairConfirm") {
            if (!m_pairing->canConfirm()) return error(tr("There is no device waiting for confirmation."));
            m_pairing->confirmDevice();
        } else if (operation=="storageNetworkPairCancel") m_pairing->cancel();
        else if (operation=="storageNetworkPairScan") {
            const auto code=request.value("code").toString();
            if (code.isEmpty() || code.size()>8192) return error(tr("Invalid pairing link."));
            m_pairing->scanCode(code);
        } else if (operation=="storageNetworkPairInvite") {
            const auto id=request.value("device").toString(); bool nearby=false;
            for (const auto &value:m_network->nearbyDevices()) if (value.toMap().value("id").toString()==id) {nearby=true;break;}
            if (!nearby) return error(tr("The device is no longer nearby."));
            m_pairing->inviteDevice(id);
        } else return error(tr("Unknown pairing operation."));
        return {{"accepted",true}};
    }
    if (operation=="storageNetworkUpload") {
        const auto peer=request.value("peer").toString(); const auto values=request.value("files").toArray();
        if (peer.isEmpty() || peer.size()>256 || values.isEmpty() || values.size()>64) return error(tr("Choose files to send."));
        bool connected=false;
        for (const auto &value:m_network->hosts()) if (value.toMap().value("peerId").toString()==peer) {connected=true;break;}
        if (!connected) return error(tr("The device is disconnected."));
        if (m_network->uploading()) return error(tr("Files are already being sent."));
        QStringList files;
        for (const auto &value:values) {
            const auto file=value.toString();
            if (file.isEmpty() || file.size()>4096 || file.contains(QChar::Null) || !QDir::isAbsolutePath(file)) return error(tr("Invalid file path."));
            files<<file;
        }
        // NetworkDriveController confines every file to this container's Files.
        if (!m_network->uploadFiles(peer,files)) return error(m_network->status());
        return {{"accepted",true}};
    }
    const auto peer=request.value("peer").toString(),path=request.value("path").toString(),cursor=request.value("cursor").toString();
    if (peer.isEmpty() || peer.size()>256 || path.size()>4096 || cursor.size()>512 || path.contains('\\') || path.contains(QChar::Null)
        || (!path.isEmpty() && (path.startsWith('/') || QDir::cleanPath(path)!=path || path==".." || path.startsWith("../"))))
        return error(tr("Invalid device path."));
    bool connected=false;
    for (const auto &value:m_network->hosts()) if (value.toMap().value("peerId").toString()==peer) {connected=true;break;}
    if (!connected || m_network->busy()) return error(tr("The device is disconnected or busy."));
    if (operation=="storageNetworkPage") {
        const int offset=request.value("offset").toInt(-1);
        if (peer!=m_network->currentHost() || path!=m_network->currentPath() || offset<0 || offset%256!=0
            || offset>=m_network->entries().size()) return error(tr("The device listing has changed."));
        m_networkPageOffset=offset;
        if (m_models) m_models->publishStorageNetwork();
        return {{"accepted",true}};
    }
    if (operation=="storageNetworkBrowse") {
        if (!cursor.isEmpty() && (peer!=m_network->currentHost() || path!=m_network->currentPath() || cursor!=m_network->nextCursor()))
            return error(tr("The device listing has changed."));
        m_networkPageOffset=cursor.isEmpty()?0:int(m_network->entries().size());
        m_network->browseContainer(peer,path,cursor);
        return {{"accepted",true}};
    }
    if (operation=="storageNetworkDownload") {
        if (peer!=m_network->currentHost()) return error(tr("The device listing has changed."));
        bool listed=false;
        for (const auto &value:m_network->entries()) {
            const auto row=value.toMap(); const auto name=row.value("name").toString();
            const auto candidate=m_network->currentPath().isEmpty()?name:m_network->currentPath()+'/'+name;
            if (!row.value("directory").toBool() && candidate==path) {listed=true;break;}
        }
        if (!listed) return error(tr("The selected file is no longer listed."));
        m_network->downloadToFiles(path);
        return {{"accepted",true}};
    }
    return error(tr("Unknown device operation."));
}

void BackendRuntime::publishStatus()
{
    const QJsonObject state{{"updatedAt", QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)},
        {"pid", QString::number(QCoreApplication::applicationPid())}, {"ownsNetwork", m_ownership && m_ownership->owned()},
        {"signedIn", m_account && m_account->signedIn()}, {"connected", m_network && m_network->connected()},
        {"containerReady", m_network && m_network->containerReady()}, {"synchronizing", m_network && m_network->synchronizing()},
        {"nearbyDevices", m_network ? m_network->nearbyDevices().size() : 0},
        {"hosting", m_network && m_network->hosting()}, {"serverConfigured", m_network && !m_network->relayUrl().isEmpty()},
        {"codeRequired", m_account && m_account->codeRequired()},
        {"phase", m_network ? m_network->localPeer()->phase() : QString()},
        {"status", m_network ? m_network->synchronizationStatus() : QString()},
#if defined(Q_OS_MACOS) || defined(Q_OS_WIN) || (defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID))
        {"systemDrive", m_systemDrive ? m_systemDrive->state() : QJsonObject{}}};
#else
        {"systemDrive", QJsonObject{}}};
#endif
    iiFileProvider::SaveFile file(m_options.statusFile);
    if (file.open(QIODevice::WriteOnly) && file.setPermissions(iiFileProvider::FileDevice::ReadOwner | iiFileProvider::FileDevice::WriteOwner)) {
        file.write(QJsonDocument(state).toJson(QJsonDocument::Compact));
        file.commit();
    }
}
