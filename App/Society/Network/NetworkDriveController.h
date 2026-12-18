#include <iiFileProvider>
#pragma once
#include <iiWebServer>
#include <iiSocietyHelper>
#include "Society/Account/AccountController.h"
#include "NearbyDevices.h"
#include "AutomaticPairing.h"
#include "MobileSyncActivity.h"
#include "RemoteContainerAccess.h"
#include <iiPhotoLibrary>
#include <iiSocietyContainer>
#include <iiSocietyHelper/Sync/RemoteUpload.h>
#include <QList>
#include <QPointer>
#include <QSet>
#if !defined(Q_OS_IOS) && !defined(Q_OS_ANDROID) && !defined(Q_OS_WASM) && !defined(SOCIETY_CLIENT_ONLY)
#include <iiSocietyHelper>
#endif
#include <QtQmlIntegration/qqmlintegration.h>

class NetworkDriveController : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString containerPath READ containerPath WRITE setContainerPath NOTIFY configurationChanged)
    Q_PROPERTY(QUrl relayUrl READ relayUrl WRITE setRelayUrl NOTIFY configurationChanged)
    Q_PROPERTY(Mode mode READ mode CONSTANT)
    Q_PROPERTY(bool hostModeAvailable READ hostModeAvailable CONSTANT)
    Q_PROPERTY(bool hosting READ hosting NOTIFY stateChanged)
    Q_PROPERTY(AccountController *accountSession READ accountSession WRITE setAccountSession NOTIFY authChanged)
    Q_PROPERTY(QObject *accountManager READ accountManager NOTIFY authChanged)
    Q_PROPERTY(bool signedIn READ signedIn NOTIFY authChanged)
    Q_PROPERTY(bool authBusy READ authBusy NOTIFY authChanged)
    Q_PROPERTY(bool codeRequired READ codeRequired NOTIFY authChanged)
    Q_PROPERTY(QString authError READ authError NOTIFY authChanged)
    Q_PROPERTY(bool connected READ connected NOTIFY stateChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY stateChanged)
    Q_PROPERTY(QString status READ status NOTIFY stateChanged)
    Q_PROPERTY(QVariantList hosts READ hosts NOTIFY hostsChanged)
    Q_PROPERTY(QVariantList entries READ entries NOTIFY entriesChanged)
    Q_PROPERTY(QString currentHost READ currentHost NOTIFY entriesChanged)
    Q_PROPERTY(QString currentPath READ currentPath NOTIFY entriesChanged)
    Q_PROPERTY(QString nextCursor READ nextCursor NOTIFY entriesChanged)
    Q_PROPERTY(QString transport READ transport NOTIFY stateChanged)
    Q_PROPERTY(QVariantList nearbyDevices READ nearbyDevices NOTIFY discoveryChanged)
    Q_PROPERTY(bool discovering READ discovering NOTIFY discoveryChanged)
    Q_PROPERTY(QString discoveryStatus READ discoveryStatus NOTIFY discoveryChanged)
    Q_PROPERTY(QVariantList pairingQueue READ pairingQueue NOTIFY discoveryChanged)
    Q_PROPERTY(QString automaticPairingStatus READ automaticPairingStatus NOTIFY discoveryChanged)
    Q_PROPERTY(bool automaticPairingEnabled READ automaticPairingEnabled NOTIFY discoveryChanged)
    Q_PROPERTY(bool synchronizationAvailable READ synchronizationAvailable NOTIFY synchronizationChanged)
    Q_PROPERTY(bool synchronizing READ synchronizing NOTIFY synchronizationChanged)
    Q_PROPERTY(QString synchronizationStatus READ synchronizationStatus NOTIFY synchronizationChanged)
    Q_PROPERTY(QVariantMap namespaceState READ namespaceState NOTIFY synchronizationChanged)
    Q_PROPERTY(bool containerReady READ containerReady NOTIFY synchronizationChanged)
    Q_PROPERTY(bool hostConnectionReady READ hostConnectionReady NOTIFY synchronizationChanged)
    Q_PROPERTY(bool workspaceReady READ workspaceReady NOTIFY connectionChanged)
    Q_PROPERTY(bool reconnecting READ reconnecting NOTIFY connectionChanged)
    Q_PROPERTY(QObject *photos READ photos CONSTANT)
public:
    enum Mode { ClientMode, HostMode };
    Q_ENUM(Mode)
    explicit NetworkDriveController(QObject *parent = nullptr);
    NetworkDriveController(DiscoveryService *service, QHostAddress bindAddress, QObject *parent = nullptr);
    ~NetworkDriveController() override;
    Mode mode() const { return m_mode; }
    bool hostModeAvailable() const;
    bool hosting() const { return m_mode == HostMode && m_storage.has_value() && (m_local.hosting() || m_peer.isReady()); }
    QString containerPath() const { return m_container; }
    // Same-thread selections raised by a direct observer are serialized. The
    // last requested path wins after the current notification returns.
    void setContainerPath(const QString &path);
    // The owning desktop service opts its local package into account replica
    // synchronization. Browsing-only integrations retain their existing policy.
    void setDesktopAccountReplicaEnabled(bool enabled);
    // Desktop GUI and background service must acquire one process lease first.
    void setRuntimeEnabled(bool enabled);
    // Final process exit only; normal ownership handoff must still drain.
    void shutdownForProcessExit();
    bool runtimeEnabled() const { return m_runtimeEnabled; }
    void setApplicationState(Qt::ApplicationState state);
    MobileSyncActivity *backgroundActivity() { return &m_background; }
    QUrl relayUrl() const { return m_relayUrl; }
    QUrl activeRelayUrl() const { return m_session.relayUrl.isEmpty() ? m_relayUrl : m_session.relayUrl; }
    iiWebServer::Peer *peer() { return &m_peer; }
    iiWebServer::LanPeer *localPeer() { return &m_local; }
    NearbyDevices *discovery() { return &m_nearby; }
    QVariantList nearbyDevices() const;
    bool discovering() const { return m_nearby.active(); }
    QString discoveryStatus() const { return m_nearby.status(); }
    bool startLocalHost(bool automatic = false);
    bool joinLocalHost(const QString &qr, bool automatic = false);
    QVariantList pairingQueue() const { return m_automatic.queue(); }
    QString automaticPairingStatus() const;
    bool automaticPairingEnabled() const { return m_relayUrl.isEmpty() || m_managedRelay ? m_automatic.enabled() : m_serverEnabled; }
    bool automaticPairingActive() const { return m_automatic.active(); }
    Q_INVOKABLE void pauseAutomaticPairing(bool remember = true);
    Q_INVOKABLE void resumeAutomaticPairing();
    void setRelayUrl(const QUrl &url);
    static bool validServerUrl(const QUrl &url);
    // Resolve only an authority-advertised path or an HTTPS-controlled account
    // subdomain. Reject credentials, ambiguous paths and unrelated domains.
    static QUrl managedRelayUrl(const QUrl &accountOrigin, const QString &endpoint);
    Q_INVOKABLE bool configureServer(const QUrl &url);
    AccountController *accountSession() const { return m_account; }
    void setAccountSession(AccountController *account);
    iisacc::accounts::AccountManager *accountManager() const { return m_account ? m_account->manager() : nullptr; }
    bool signedIn() const { return m_account && m_account->signedIn(); }
    bool authBusy() const { return m_account && m_account->busy(); }
    bool codeRequired() const { return m_account && m_account->codeRequired(); }
    QString authError() const { return m_account ? m_account->errorString() : QString(); }
    bool connected() const { return (m_localActive && (m_local.hosting() || m_local.connected())) || m_peer.isReady(); }
    bool busy() const { return m_remote.busy(); }
    QString status() const { return m_status; }
    QVariantList hosts() const;
    QVariantList entries() const { return m_remote.entries(); }
    QString currentHost() const { return m_remote.host(); }
    QString currentPath() const { return m_remote.path(); }
    QString nextCursor() const { return m_remote.nextCursor(); }
    QString transport() const { return m_remote.transport(); }
    bool synchronizationAvailable() const {
        return m_sync.available() && connected() && ((m_localActive
            && m_nearby.authenticated() && !m_local.pairedDeviceIds().isEmpty()) || (m_peer.isReady() && !m_peer.peers().isEmpty()));
    }
    QVariantMap namespaceState() const { return m_namespace.toVariantMap(); }
    bool synchronizing() const { return m_sync.busy(); }
    QString synchronizationStatus() const;
    bool containerReady() const;
    bool hostConnectionReady() const;
    bool workspaceReady() const { return hostModeAvailable() || containerReady(); }
    bool reconnecting() const;
    QObject *photos() const { return m_photos; }
    Q_INVOKABLE void synchronizeNow();
    // Native integrations may supply an authenticated session. Mode/platform
    // policy overrides host options; the relay still verifies the credential.
    bool startSession(iiWebServer::PeerOptions options);
    Q_INVOKABLE void connectSession();
    Q_INVOKABLE void disconnectSession();
    Q_INVOKABLE void refresh();
    // Switching between Files and the full container starts a fresh listing;
    // a cursor from one namespace is never used to continue the other.
    Q_INVOKABLE void browse(const QString &host, const QString &path = {}, const QString &cursor = {});
    // Browse every logical section of the account-registered host. The local
    // independent container is never adopted or replaced by this operation.
    void browseContainer(const QString &host, const QString &path = {}, const QString &cursor = {});
    Q_INVOKABLE void download(const QString &path, const QUrl &destination);
    Q_INVOKABLE void downloadToFiles(const QString &path);
    // Send regular files from this container's Files to one authorized
    // device's Files, one after another under their own names. Existing
    // names on the device are never replaced.
    bool uploadFiles(const QString &host, const QStringList &files);
    bool uploading() const { return m_upload.busy() || !m_uploadQueue.isEmpty(); }
signals:
    void connectionChanged();
    void configurationChanged();
    void authChanged();
    void stateChanged();
    void hostsChanged();
    void entriesChanged();
    void discoveryChanged();
    void downloadFinished(QUrl file);
    void transportStopped();
    void synchronizationChanged();
    void containerSynchronized(QString peer);
    void mirrorChanged();
    void synchronizationProgress(QString path, qint64 completedBytes, qint64 totalBytes);
protected:
    // Native entry points select the build platform; integration fixtures can
    // construct both device kinds without making the role a mutable setting.
    NetworkDriveController(Mode deviceMode, DiscoveryService *service, QHostAddress bindAddress, QObject *parent);
private:
    // A transport start may emit direct Qt notifications while stopping the
    // previous route. Its authority and selected storage must still describe
    // the same request before that older start is allowed to continue.
    enum class TransportScope { All, Relay, Local };
    struct TransportSelection {
        QPointer<AccountController> account;
        quint64 accountRevision = 0, transportRevision = 0, relayRevision = 0, localRevision = 0;
        TransportScope transportScope = TransportScope::All;
        QString path, scope, host, container, session, device;
        QUrl relay;
        bool hadAccount = false, signedIn = false, managedRelay = false;
        bool runtimeEnabled = false, suspended = false, exiting = false;
    };
    // Captures only the current selection; it does not retain account ownership
    // or grant access to storage. Call on the controller's Qt thread.
    TransportSelection transportSelection(TransportScope scope = TransportScope::All) const;
    // Rejects a snapshot after account destruction, a changed authority or
    // runtime, or a newer request in the selected transport scope. Independent
    // LAN and managed-relay starts need not cancel one another. No side effects.
    bool transportSelectionIsCurrent(const TransportSelection &selection) const;
    QJsonObject handleGeneration(const QString &peer, const QJsonObject &request);
#if !defined(Q_OS_IOS) && !defined(Q_OS_ANDROID) && !defined(Q_OS_WASM) && !defined(SOCIETY_CLIENT_ONLY)
    iiSocietyHelper::Generation::Host m_generationHost;
#endif
    bool startSessionImpl(iiWebServer::PeerOptions options, bool accountSession);
    void restartSession();
    void stopTransport();
    void stopAutomaticLocalTransport();
    void disconnectSessionImpl(bool remember);
    void response(const QString &id, const QJsonObject &result, const QString &transport);
    void startNextUpload();
    void cancelUploads();
    void fail(const QString &message);
    void updateDiscovery();
    void requestAccountPairingCredentials();
    void updateSynchronization();
    void invalidateHostConnection();
    QString accountSyncScope() const;
    // Compare the selected desktop package with the signed-in account's drive.
    // A mismatch denies synchronization authority without denying local access.
    bool localAccountDriveMismatch() const;
    bool desktopAccountReplica() const;
    QString m_registeredHost, m_registeredContainer, m_registeredScope;
    QString accountHost() const;
    QString accountContainer() const;
    bool pairingAuthenticated() const;
    void restoreServerConfiguration();
    void reconcileManagedRelay();
    void updateServerSession();
    void refreshContainerState();
    void updateBackgroundActivity();
    void finishBackgroundActivityIfIdle();
    void suspendForBackground();
    // The account-owned discovery timer follows the active network owner's
    // lifecycle. Client-only devices do not need desktop replication enabled.
    void updateManagedRelayDiscovery();
    QString request(const QString &host, const QJsonObject &payload);
    QPointer<AccountController> m_account;
    // Direct Qt observers can replace the borrowed account or start a newer
    // discovery pass before an earlier operation has returned.
    quint64 m_accountSelectionRevision = 0, m_discoveryRevision = 0;
    // Whole-connection requests supersede both routes. Managed relay and LAN
    // starts have separate revisions because both routes can coexist.
    quint64 m_transportIntentRevision = 0;
    quint64 m_relayIntentRevision = 0, m_localIntentRevision = 0;
    // Active stop scopes temporarily block their captured host generations.
    // An actually stopped or replaced route gets a new generation; a cancelled
    // stop can retain the old one. Separate LAN/relay scopes preserve the
    // independent route. Access is confined to this controller's Qt thread.
    quint64 m_localHostRequestGeneration = 0, m_relayHostRequestGeneration = 0;
    QList<quint64> m_retiringLocalHostGenerations, m_retiringRelayHostGenerations;
    iiWebServer::Peer m_peer;
    iiWebServer::LanPeer m_local;
    iiSocietyHelper::Sync::RemoteFiles m_remote;
    RemoteContainerAccess m_containerAccess;
    iiSocietyHelper::Sync::Controller m_sync;
    iiSocietyHelper::Sync::RemoteUpload m_upload;
    QStringList m_uploadQueue;
    QString m_uploadHost;
    int m_uploadSent = 0;
    iiPhotoLibrary::PhotoController *m_photos;
    QSet<QString> m_verifiedSyncPeers;
    NearbyDevices m_nearby;
    AutomaticPairing m_automatic;
    MobileSyncActivity m_background;
    QHostAddress m_localBindAddress;
    QTimer m_discoveryTimer;
    // Owned by this runtime; the delay gives an authenticated LAN host a short
    // connection opportunity before starting account relay discovery.
    QTimer m_relayDiscoveryDelay;
    bool m_relayDiscoveryStarted = false, m_relayWaitingForLan = false;
    bool m_localActive = false;
    bool m_containerBrowsing = false;
    std::optional<iiSocietyContainer::SharedStorage> m_storage;
    QString m_container, m_status;
    // Only the owning thread accesses this transition. A nested selection
    // replaces the pending path without reentering transport or lease cleanup.
    QString m_pendingContainerPath;
    bool m_containerSelectionActive = false;
    QUrl m_relayUrl;
    iiWebServer::PeerOptions m_session;
    const Mode m_mode;
    bool m_accountSession = false;
    bool m_serverEnabled = false;
    bool m_managedRelay = false;
    bool m_desktopAccountReplicaEnabled = false;
    bool m_suspended = false, m_runtimeEnabled = true;
    bool m_exitShutdown = false;
    bool m_backgroundExpired = false;
    bool m_continuedSyncRequested = false;
    std::unique_ptr<iiFileProvider::LockFile> m_clientLease;
    Qt::ApplicationState m_applicationState = Qt::ApplicationActive;
    QString m_discoverySession;
    QJsonObject m_mirror;
    QJsonObject m_namespace;
    QString m_containerIdentifier, m_primaryHost, m_inspectionScope;
    QString m_validatedHost;
    QStringList m_syncHosts;
    bool m_containerStateKnown = false;
    QString m_syncPath;
    qint64 m_syncDone = 0, m_syncTotal = 0;
};
