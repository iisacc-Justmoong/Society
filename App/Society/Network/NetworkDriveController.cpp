#include <iiFileProvider>
#include "NetworkDriveController.h"
#include "PairingCredentials.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSysInfo>
#include <QUuid>
#include <utility>

namespace {
constexpr NetworkDriveController::Mode nativeDeviceMode() {
#if defined(Q_OS_IOS) || defined(Q_OS_ANDROID) || defined(Q_OS_WASM) || defined(SOCIETY_CLIENT_ONLY)
    return NetworkDriveController::ClientMode;
#else
    return NetworkDriveController::HostMode;
#endif
}
constexpr int RelayFallbackDelayMs = 1000;
constexpr int LanConnectionGraceMs = 10000;
}

NetworkDriveController::NetworkDriveController(QObject *parent)
    : NetworkDriveController(nullptr, QHostAddress::AnyIPv4, parent) {}
NetworkDriveController::NetworkDriveController(DiscoveryService *service, QHostAddress bindAddress, QObject *parent)
    : NetworkDriveController(nativeDeviceMode(), service, bindAddress, parent) {}
NetworkDriveController::NetworkDriveController(Mode deviceMode, DiscoveryService *service, QHostAddress bindAddress, QObject *parent)
    : QObject(parent), m_remote([this](const auto &peer, const auto &payload) {
          return m_containerBrowsing ? m_containerAccess.request(peer, payload, accountSyncScope(), accountContainer())
                                     : request(peer, payload);
      }), m_containerAccess([this](const auto &peer, const auto &payload) { return request(peer, payload); },
          RemoteContainerAccess::PagePolicy::RequireReturnedChild),
      m_sync([this](const auto &peer, const auto &payload) { return request(peer, payload); }),
      m_upload([this](const auto &peer, const auto &payload) { return request(peer, payload); }),
      m_photos(new iiPhotoLibrary::PhotoController([this](const auto &peer, const auto &payload) { return request(peer, payload); }, this)), m_nearby(service, bindAddress),
      m_automatic(&m_nearby, &m_local, [this] { return startLocalHost(true); },
          [this](const QString &link) { return joinLocalHost(link, true); }, [this] { stopAutomaticLocalTransport(); }),
      m_localBindAddress(bindAddress), m_mode(deviceMode) {
    connect(this, &NetworkDriveController::stateChanged, this, &NetworkDriveController::connectionChanged);
    connect(this, &NetworkDriveController::discoveryChanged, this, &NetworkDriveController::connectionChanged);
    connect(this, &NetworkDriveController::synchronizationChanged, this, &NetworkDriveController::connectionChanged);
    connect(this, &NetworkDriveController::authChanged, this, &NetworkDriveController::connectionChanged);
    m_local.setPairingAuthentication(
        [this](const QByteArray &context) { return pairingAuthenticated() ? SocietyPairingCredentials::sign(m_account->pairingCredentials(), context) : QJsonObject{}; },
        [this](const QByteArray &context, const QJsonObject &proof) { return pairingAuthenticated() && SocietyPairingCredentials::verify(m_account->pairingCredentials(), context, proof); });
    connect(m_photos, &iiPhotoLibrary::PhotoController::progress, &m_background, &MobileSyncActivity::update);
    connect(&m_sync, &iiSocietyHelper::Sync::Controller::verificationProgress, this,
        [this](const QString &path, qint64 done, qint64 total) {
            m_background.update("verification/" + path, done, total);
        });
    connect(m_photos, &iiPhotoLibrary::PhotoController::contentsChanged, &m_sync, &iiSocietyHelper::Sync::Controller::synchronizeNow);
    connect(m_photos, &iiPhotoLibrary::PhotoController::changed, this, [this] {
        updateBackgroundActivity();
        // The photo catalog emits contentsChanged and starts its remote cycle
        // after changed. Let those operations start before finishing the batch.
        QTimer::singleShot(0, this, &NetworkDriveController::finishBackgroundActivityIfIdle);
    });
    connect(&m_remote, &iiSocietyHelper::Sync::RemoteFiles::stateChanged, this, [this] {
        if (!m_remote.status().isEmpty()) m_status = m_remote.status();
        emit stateChanged();
    });
    connect(&m_remote, &iiSocietyHelper::Sync::RemoteFiles::entriesChanged, this, &NetworkDriveController::entriesChanged);
    connect(&m_containerAccess, &RemoteContainerAccess::completed, &m_remote, &iiSocietyHelper::Sync::RemoteFiles::receive);
    connect(&m_remote, &iiSocietyHelper::Sync::RemoteFiles::downloadFinished, this, &NetworkDriveController::downloadFinished);
    connect(&m_upload, &iiSocietyHelper::Sync::RemoteUpload::stateChanged, this, [this] {
        if (m_upload.busy() && !m_upload.status().isEmpty()) m_status = m_upload.status();
        emit stateChanged();
    });
    connect(&m_upload, &iiSocietyHelper::Sync::RemoteUpload::uploadFinished, this, [this] {
        ++m_uploadSent;
        if (m_uploadQueue.isEmpty()) { m_status = tr("Sent %n file(s) to the device.", nullptr, m_uploadSent); emit stateChanged(); }
        else QTimer::singleShot(0, this, &NetworkDriveController::startNextUpload);
    });
    connect(&m_upload, &iiSocietyHelper::Sync::RemoteUpload::uploadFailed, this, [this](const QString &message) {
        m_uploadQueue.clear(); fail(message);
    });
    connect(&m_sync, &iiSocietyHelper::Sync::Controller::changed, this, [this] {
        // Content retries do not revoke an authenticated, ready host. Only
        // authority/protocol mismatches invalidate this connection milestone;
        // transport and account changes are invalidated by updateSynchronization.
        const auto error = m_sync.errorString();
        if (QStringList{"account_host_mismatch", "container_account_binding_mismatch",
                "invalid_host_identity", "different_primary_host", "remote_container_or_manifest_changed",
                "namespace_authority_protocol_required", "host_mirror_protocol_required"}.contains(error))
            invalidateHostConnection();
        if (!m_sync.busy() && !m_photos->busy() && !m_sync.errorString().isEmpty()) {
            m_continuedSyncRequested = false; m_background.release(false);
            if (!hostModeAvailable() && (m_applicationState == Qt::ApplicationSuspended || m_applicationState == Qt::ApplicationHidden))
                suspendForBackground();
        }
        updateBackgroundActivity();
        emit synchronizationChanged();
    });
    connect(&m_sync, &iiSocietyHelper::Sync::Controller::namespaceChanged, this, [this](const QJsonObject &state) {
        if (m_namespace == state) return;
        m_namespace = state; emit synchronizationChanged();
    });
    connect(&m_sync, &iiSocietyHelper::Sync::Controller::hostValidated, this, [this](const QString &peer) {
        // Ready cached metadata still needs a fresh authenticated host check.
        // Uploading the phone's photo backlog must not keep onboarding open.
        if (!hostModeAvailable() && signedIn() && connected() && m_syncHosts.contains(peer)) {
            m_validatedHost = peer;
            m_account->rememberHostConnection(peer, accountContainer(), m_nearby.connectionHints(peer));
            refreshContainerState();
            emit synchronizationChanged();
        }
    });
    connect(&m_sync, &iiSocietyHelper::Sync::Controller::synchronized, this, [this](const QString &peer) {
        // A completed round also refreshes the authenticated host milestone.
        if (!hostModeAvailable() && signedIn() && connected() && m_syncHosts.contains(peer))
            m_validatedHost = peer;
        if (!m_validatedHost.isEmpty() && m_account)
            m_account->rememberHostConnection(m_validatedHost, accountContainer(), m_nearby.connectionHints(m_validatedHost));
        m_photos->refresh();
        if (!hostModeAvailable()) refreshContainerState();
        QTimer::singleShot(0, this, &NetworkDriveController::finishBackgroundActivityIfIdle);
        m_syncPath.clear(); emit synchronizationChanged(); emit containerSynchronized(peer);
        // Only the common idle check may finish the grant. A peer completion
        // can enqueue another file pass or the next photo transfer.
    });
    connect(&m_sync, &iiSocietyHelper::Sync::Controller::progress, this, [this](const QString &path, qint64 done, qint64 total) {
        m_syncPath = path; m_syncDone = done; m_syncTotal = total;
        m_background.update(path, done, total);
        emit synchronizationChanged(); emit synchronizationProgress(path, done, total);
    });
    connect(&m_sync, &iiSocietyHelper::Sync::Controller::mirrorChanged, this, [this](const QJsonObject &binding) {
        if (m_mirror == binding) return;
        m_mirror = binding;
        if (!hostModeAvailable()) { m_containerStateKnown = false; refreshContainerState(); }
        emit mirrorChanged(); emit synchronizationChanged();
        QTimer::singleShot(0, this, &NetworkDriveController::updateDiscovery);
    });
    connect(&m_sync, &iiSocietyHelper::Sync::Controller::containerInspected, this,
        [this](const QString &path, const QString &scope, const QJsonObject &binding, const QString &identifier, const QString &primary) {
            if (hostModeAvailable() || path != m_container || scope != m_inspectionScope) return;
            const bool mirrorUpdated = m_mirror != binding;
            const bool changed = !m_containerStateKnown || mirrorUpdated || m_containerIdentifier != identifier || m_primaryHost != primary;
            m_mirror = binding; m_containerIdentifier = identifier; m_primaryHost = primary; m_containerStateKnown = true;
            if (mirrorUpdated) emit mirrorChanged();
            if (changed) emit synchronizationChanged();
            updateDiscovery();
        });
    connect(&m_automatic, &AutomaticPairing::changed, this, &NetworkDriveController::discoveryChanged);
    connect(&m_automatic, &AutomaticPairing::changed, this, &NetworkDriveController::updateDiscovery, Qt::QueuedConnection);
    connect(&m_nearby, &NearbyDevices::changed, this, &NetworkDriveController::discoveryChanged);
    connect(&m_nearby, &NearbyDevices::changed, this, &NetworkDriveController::updateManagedRelayDiscovery);
    connect(&m_nearby, &NearbyDevices::identityEnding, &m_local, &iiWebServer::LanPeer::stop);
    connect(&m_nearby, &NearbyDevices::authenticationEnding, &m_local, &iiWebServer::LanPeer::stop);
    connect(&m_local, &iiWebServer::LanPeer::paired, &m_nearby, &NearbyDevices::complete);
    connect(&m_local, &iiWebServer::LanPeer::paired, this, [this](const QString &id) {
        if (!pairingAuthenticated() || (!m_local.hosting() && id != accountHost())) { m_local.stop(); return; }
        m_verifiedSyncPeers.insert(id);
        if (m_account && signedIn()) {
            QString name = m_local.peerName(), kind;
            for (const auto &value : m_nearby.devices()) {
                const auto row = value.toMap();
                if (row.value("id").toString() == id) { name = row.value("name").toString(); kind = row.value("kind").toString(); break; }
            }
            m_account->rememberPairedDevice(id, name, kind);
            if (!m_local.hosting())
                m_account->rememberHostConnection(id, accountContainer(), m_nearby.connectionHints(id));
        }
        if (m_automatic.enabled() && !m_local.hosting()) browse(id);
        updateDiscovery();
    });
    m_discoveryTimer.setInterval(5000);
    // The network controller may be moved to its account worker thread.
    // Parenting the member timer keeps its affinity with the controller; its
    // C++ lifetime remains bounded by the controller's member lifetime.
    m_relayDiscoveryDelay.setParent(this);
    m_relayDiscoveryDelay.setObjectName(QStringLiteral("NetworkDriveController.relayDiscoveryDelay"));
    m_relayDiscoveryDelay.setSingleShot(true);
    connect(&m_relayDiscoveryDelay, &QTimer::timeout, this, [this] {
        if (!m_account || !signedIn() || !m_runtimeEnabled || m_suspended || m_exitShutdown
            || !(m_desktopAccountReplicaEnabled || !hostModeAvailable())) return;
        const auto host = accountHost();
        if (!host.isEmpty() && m_local.connected() && m_local.pairedDeviceIds().contains(host)) return;
        // The account is borrowed and may also serve another runtime. Keep
        // this controller's interest independent of every other consumer.
        const QPointer<NetworkDriveController> alive(this);
        const QPointer<AccountController> account(m_account);
        m_relayDiscoveryStarted = true;
        const bool registered = account->setManagedRelayDiscoveryEnabled(this, true);
        if (alive && account == m_account && !registered) m_relayDiscoveryStarted = false;
    });
    connect(&m_discoveryTimer, &QTimer::timeout, this, [this] {
        if (!hostModeAvailable()) refreshContainerState();
        updateDiscovery();
    });
    m_status = tr("Connect on your local network or through your own Society server.");
    connect(&m_local, &iiWebServer::LanPeer::changed, this, [this] {
        emit discoveryChanged();
        emit synchronizationChanged();
        if (m_localActive) {
            if (!m_local.errorString().isEmpty()) m_status = m_local.errorString();
            else if (m_local.hosting()) m_status = tr("Hosting Files on the local network.");
            else if (m_local.connected()) m_status = tr("Connected directly over the local network.");
            else m_status = tr("Connecting to the desktop on the local network…");
            if (!m_local.connected() && !m_local.hosting() && m_local.phase() == "error") {
                m_remote.reset();
            }
            emit stateChanged(); emit hostsChanged();
        }
        updateSynchronization();
        updateManagedRelayDiscovery();
    });
    connect(&m_local, &iiWebServer::LanPeer::completed, this, &NetworkDriveController::response);
    connect(&m_peer, &iiWebServer::Peer::stateChanged, this, [this] {
        if (m_peer.isReady() && (!signedIn() || m_peer.accountId() != m_account->manager()->account()->sub())) {
            m_peer.stop(); fail(tr("The server verified a different account. Check its account authority."));
            emit discoveryChanged(); return;
        }
        if (!m_peer.isReady()) {
            m_verifiedSyncPeers.clear();
            if (m_localActive && m_nearby.authenticated())
                for (const auto &id : m_local.pairedDeviceIds()) m_verifiedSyncPeers.insert(id);
        }
        if (m_peer.isReady()) m_status = hosting() ? tr("Hosting Files for your account.") : tr("Connected to your devices.");
        else if (!m_peer.errorString().isEmpty()) m_status = m_peer.errorString();
        updateSynchronization();
        emit stateChanged();
        emit discoveryChanged();
    });
    connect(&m_peer, &iiWebServer::Peer::peersChanged, this, &NetworkDriveController::hostsChanged);
    connect(&m_peer, &iiWebServer::Peer::peersChanged, this, &NetworkDriveController::updateSynchronization);
    connect(&m_peer, &iiWebServer::Peer::completed, this, &NetworkDriveController::response);
    if (!hostModeAvailable()) {
        connect(&m_background, &MobileSyncActivity::expired, this, [this] {
            m_backgroundExpired = true;
            m_continuedSyncRequested = false;
            if (m_applicationState == Qt::ApplicationSuspended || m_applicationState == Qt::ApplicationHidden)
                suspendForBackground();
        });
        connect(this, &NetworkDriveController::stateChanged, this, &NetworkDriveController::updateBackgroundActivity);
        connect(this, &NetworkDriveController::discoveryChanged, this, &NetworkDriveController::updateBackgroundActivity);
    }
    if (auto *app = qobject_cast<QGuiApplication *>(QCoreApplication::instance())) {
        connect(app, &QGuiApplication::applicationStateChanged, this, &NetworkDriveController::setApplicationState);
        setApplicationState(app->applicationState());
    }
}
NetworkDriveController::~NetworkDriveController() {
    // Final stop signals must not schedule another relay lookup while members
    // are being destroyed; the account remains externally owned.
    m_runtimeEnabled = false; m_relayDiscoveryDelay.stop();
    if (m_account) m_account->setManagedRelayDiscoveryEnabled(this, false);
    m_relayDiscoveryStarted = false;
    m_background.release();
    m_discoveryTimer.stop();
    if (!m_exitShutdown) { m_nearby.clear(); disconnectSessionImpl(false); }
    if (!hostModeAvailable()) m_sync.shutdownAsync();
    // Members emit their final stop signals before QObject clears external
    // QPointers. No UI may inspect the already-destroyed discovery member then.
    m_local.disconnect(); m_peer.disconnect(); m_nearby.disconnect();
    m_sync.disconnect(); m_remote.disconnect(); m_containerAccess.disconnect(); m_upload.disconnect();
}
void NetworkDriveController::shutdownForProcessExit() {
    if (m_exitShutdown) return;
    m_exitShutdown = true;
    m_runtimeEnabled = false;
    m_relayDiscoveryDelay.stop(); m_relayDiscoveryStarted = false;
    if (m_account) m_account->setManagedRelayDiscoveryEnabled(this, false);
#if !defined(Q_OS_IOS) && !defined(Q_OS_ANDROID) && !defined(Q_OS_WASM) && !defined(SOCIETY_CLIENT_ONLY)
    m_generationHost.shutdownAsync();
#endif
    m_photos->shutdownAsync();
    m_discoveryTimer.stop();
    m_nearby.clear();
    disconnectSessionImpl(false);
    // The owning process keeps its network lease until it has exited. That
    // lets the worker retire asynchronously without another owner entering.
    m_sync.shutdownAsync();
}
void NetworkDriveController::setApplicationState(Qt::ApplicationState state) {
    m_photos->setApplicationActive(state == Qt::ApplicationActive);
    if (hostModeAvailable()) return;
    m_applicationState = state;
    if (state == Qt::ApplicationSuspended || state == Qt::ApplicationHidden) {
        if (m_background.active() && !m_suspended) m_sync.synchronizeNow();
        else suspendForBackground();
    } else if (state == Qt::ApplicationActive) {
        refreshContainerState();
        m_backgroundExpired = false;
        m_continuedSyncRequested = true;
        if (m_suspended) {
            m_suspended = false; updateManagedRelayDiscovery(); updateDiscovery(); requestAccountPairingCredentials(); restartSession();
        }
        updateBackgroundActivity(); m_sync.synchronizeNow(); m_photos->refresh();
    }
}
void NetworkDriveController::updateBackgroundActivity() {
    if (hostModeAvailable()) return;
    if (!m_runtimeEnabled) { m_continuedSyncRequested = false; m_background.release(); return; }
    const auto photoAccess = m_photos->access();
    const bool photoWork = m_photos->active() && m_photos->busy() && (photoAccess == "full" || photoAccess == "limited");
    const bool syncWork = signedIn() && connected() && m_sync.available();
    if (m_continuedSyncRequested && m_applicationState == Qt::ApplicationActive && !m_backgroundExpired
        && (syncWork || photoWork)) {
        m_background.retainContinued(); return;
    }
    if (m_applicationState == Qt::ApplicationActive && !connected() && !m_automatic.active() && !photoWork) {
        m_background.release(); return;
    }
    if (m_applicationState == Qt::ApplicationActive && !m_backgroundExpired && signedIn()) m_background.retain();
}
void NetworkDriveController::finishBackgroundActivityIfIdle() {
    if (hostModeAvailable() || !m_background.batchActive() || m_suspended || m_sync.busy() || m_photos->busy()
        || !m_sync.errorString().isEmpty()
        || (m_backgroundExpired && m_applicationState != Qt::ApplicationActive)) return;
    m_continuedSyncRequested = false;
    m_background.release(true);
    if (m_applicationState == Qt::ApplicationSuspended || m_applicationState == Qt::ApplicationHidden)
        suspendForBackground();
}
void NetworkDriveController::synchronizeNow() {
#if defined(Q_OS_IOS)
    societyRestartSyncPresentation();
#endif
    if (!hostModeAvailable() && m_applicationState == Qt::ApplicationActive && m_runtimeEnabled && signedIn()) {
        m_continuedSyncRequested = true; m_backgroundExpired = false;
        if (m_suspended) { m_suspended = false; updateManagedRelayDiscovery(); updateDiscovery(); restartSession(); }
        updateBackgroundActivity();
    }
    m_sync.synchronizeNow(); m_photos->refresh();
}
void NetworkDriveController::suspendForBackground() {
    if (m_suspended) { m_background.release(); return; }
    m_suspended = true; updateManagedRelayDiscovery(); m_nearby.clear(); stopTransport();
    // stopTransport cancels both workers. Drain before iOS can suspend us with
    // PhotoStore's operation.lock (or a replica lock) still held.
    m_photos->waitForDone(); m_sync.closeAndWait();
    m_clientLease.reset();
    m_background.release();
    m_status = tr("Sync will resume when Society becomes active."); emit stateChanged();
}
void NetworkDriveController::setAccountSession(AccountController *account) {
    if (account == m_account || (account && account->thread() != thread())) return;
    const QPointer<NetworkDriveController> alive(this);
    const QPointer<AccountController> previous(m_account), requested(account);
    const bool requiresAccount = account != nullptr;
    const auto revision = ++m_accountSelectionRevision;
    const auto selecting = [alive, requested, requiresAccount, revision] {
        return alive && alive->m_accountSelectionRevision == revision && (!requiresAccount || requested);
    };
    const auto current = [alive, requested, selecting] {
        return selecting() && alive->m_account == requested;
    };
    disconnectSessionImpl(false);
    if (!selecting() || m_account != previous) return;
    m_relayDiscoveryDelay.stop(); m_relayDiscoveryStarted = false;
    if (m_account) {
        const QPointer<AccountController> old(m_account);
        old->setManagedRelayDiscoveryEnabled(this, false);
        if (!selecting() || m_account != old) return;
        if (old) {
            disconnect(old, nullptr, this, nullptr);
            disconnect(old->manager(), nullptr, this, nullptr);
            disconnect(old->manager()->account(), nullptr, this, nullptr);
        }
    }
    if (!selecting()) return;
    m_account = requested;
    updateManagedRelayDiscovery(); if (!current()) return;
    if (m_applicationState == Qt::ApplicationActive) m_continuedSyncRequested = true;
    m_relayUrl = QUrl(); m_serverEnabled = false; m_managedRelay = false;
    emit configurationChanged(); if (!current()) return;
    m_discoverySession.clear(); m_automatic.setEnabled(true); if (!current()) return;
    m_nearby.clear(); if (!current()) return;
    m_discoveryTimer.stop();
    if (account) {
        const QPointer<AccountController> attached(account);
        connect(account->manager()->account(), &iisacc::accounts::Account::changed, this, &NetworkDriveController::updateDiscovery);
        connect(account->manager()->account(), &iisacc::accounts::Account::changed, this, &NetworkDriveController::updateManagedRelayDiscovery);
        connect(account, &AccountController::changed, this, [this, attached] {
            if (!attached || m_account != attached) return;
            const QPointer<NetworkDriveController> alive(this);
            const auto selection = m_accountSelectionRevision;
            const auto current = [alive, attached, selection] {
                return alive && attached && alive->m_account == attached && alive->m_accountSelectionRevision == selection;
            };
            if (!signedIn()) {
                disconnectSessionImpl(false); if (!current()) return;
                m_relayUrl = QUrl(); m_managedRelay = false;
                emit configurationChanged(); if (!current()) return;
            }
            updateManagedRelayDiscovery(); if (!current()) return;
            updateDiscovery(); if (!current()) return;
            emit authChanged();
        });
        connect(account, &AccountController::sessionEnding, this, [this, attached] {
            if (!attached || m_account != attached) return;
            const QPointer<NetworkDriveController> alive(this);
            const auto selection = m_accountSelectionRevision;
            ++m_discoveryRevision;
            m_nearby.clear();
            if (!alive || !attached || m_account != attached || m_accountSelectionRevision != selection) return;
            disconnectSessionImpl(false);
        });
        connect(account, &AccountController::pairingStateRestored, this, [this, attached] {
            if (!attached || m_account != attached) return;
            const QPointer<NetworkDriveController> alive(this);
            const auto selection = m_accountSelectionRevision;
            const auto current = [alive, attached, selection] {
                return alive && attached && alive->m_account == attached && alive->m_accountSelectionRevision == selection;
            };
            restoreServerConfiguration(); if (!current()) return;
            m_automatic.setEnabled((m_relayUrl.isEmpty() || m_managedRelay) && attached->automaticPairingEnabled());
            if (!current()) return;
            updateDiscovery(); if (!current()) return;
            requestAccountPairingCredentials();
        });
        connect(account, &AccountController::pairingCredentialsRequired, this, [this, attached] {
            if (attached && m_account == attached) requestAccountPairingCredentials();
        });
        connect(account, &AccountController::pairingCredentialsChanged, this, [this, attached] {
            if (!attached || m_account != attached) return;
            const QPointer<NetworkDriveController> alive(this);
            const auto selection = m_accountSelectionRevision;
            updateManagedRelayDiscovery();
            if (alive && attached && m_account == attached && m_accountSelectionRevision == selection) updateDiscovery();
        });
        connect(account, &QObject::destroyed, this, [this, connectedAccount = account] {
            // QPointer is already null for the account being destroyed; a
            // different live account proves this is an obsolete notification.
            if (m_account && m_account.data() != connectedAccount) return;
            const QPointer<NetworkDriveController> alive(this);
            ++m_discoveryRevision;
            m_account = nullptr; m_relayDiscoveryDelay.stop(); m_relayDiscoveryStarted = false;
            m_discoveryTimer.stop();
            m_nearby.clear(); if (!alive || m_account) return;
            disconnectSessionImpl(false); if (!alive || m_account) return;
            if (m_clientLease) {
                // Keep the lease until cancellation and queued replica work
                // have drained; another local process can then safely own it.
                m_sync.closeAndWait(); if (!alive || m_account) return;
                m_clientLease.reset();
            }
            m_relayUrl = QUrl(); m_managedRelay = false;
            emit configurationChanged(); if (!alive || m_account) return;
            emit authChanged();
        });
        m_discoveryTimer.start();
    }
    if (!current()) return;
    restoreServerConfiguration(); if (!current()) return;
    updateDiscovery(); if (!current()) return;
    requestAccountPairingCredentials(); if (!current()) return;
    emit authChanged();
}
void NetworkDriveController::requestAccountPairingCredentials() {
#ifdef SOCIETY_DISABLE_SESSION_RESTORE
    if (qEnvironmentVariableIntValue("SOCIETY_TEST_ACCOUNT_DISCOVERY") != 1) return;
#else
    if (qEnvironmentVariableIntValue("SOCIETY_DISABLE_SESSION_RESTORE") == 1) return;
#endif
    if (m_account && !m_suspended && m_runtimeEnabled) m_account->requestPairingCredentials();
}
QVariantList NetworkDriveController::nearbyDevices() const {
    auto result = m_nearby.devices(); const auto connected = m_local.pairedDeviceIds();
    for (auto &value : result) {
        auto row = value.toMap(); row.insert("connected", connected.contains(row.value("id").toString()));
        for (const auto &entry : m_automatic.queue()) if (entry.toMap().value("id") == row.value("id")) row.insert("pairingState", entry.toMap().value("state"));
        value = row;
    }
    return result;
}
QVariantList NetworkDriveController::hosts() const {
    QVariantList result = m_localActive ? m_local.peers().toVariantList() : QVariantList{};
    QSet<QString> seen;
    for (const auto &entry : std::as_const(result)) seen.insert(entry.toMap().value("peerId").toString());
    for (const auto &entry : m_peer.peers().toVariantList())
        if (!seen.contains(entry.toMap().value("peerId").toString())) result.append(entry);
    return result;
}
void NetworkDriveController::updateDiscovery() {
    const QPointer<NetworkDriveController> alive(this);
    const QPointer<AccountController> account(m_account);
    const bool hadAccount = !m_account.isNull();
    const auto selection = m_accountSelectionRevision;
    const auto revision = ++m_discoveryRevision;
    const auto current = [alive, account, hadAccount, selection, revision] {
        return alive && alive->m_accountSelectionRevision == selection && alive->m_discoveryRevision == revision
            && alive->m_account == account && (!hadAccount || account);
    };
    const auto registeredHost = accountHost(), registeredContainer = accountContainer(), registeredScope = accountSyncScope();
    if (m_registeredHost != registeredHost || m_registeredContainer != registeredContainer || m_registeredScope != registeredScope) {
        m_registeredHost = registeredHost; m_registeredContainer = registeredContainer; m_registeredScope = registeredScope;
        stopTransport(); // Cancel queued transfers before applying another account authority.
        if (!current()) return;
    }
    if (m_clientLease && (m_suspended || !m_runtimeEnabled || !signedIn())) {
        m_sync.closeAndWait(); if (!current()) return;
        m_clientLease.reset();
    }
    if (!hostModeAvailable() && !m_suspended && m_runtimeEnabled && signedIn() && !m_container.isEmpty()) {
        // A consumer app can run the same Society SDK while this UI is asleep.
        // Only one process owns the device's authenticated replication session.
        const auto storage = iiSocietyContainer::SharedStorage::open(m_container, nullptr, true);
        if (storage && QDir(storage->drive().rootPath()).exists(".society-sync")) {
            if (!m_clientLease) {
                m_clientLease = std::make_unique<iiFileProvider::LockFile>(QDir(storage->drive().rootPath()).filePath(".society-sync/client-session.lock"));
                m_clientLease->setStaleLockTime(0);
            }
            if (!m_clientLease->isLocked() && !m_clientLease->tryLock()) {
                m_nearby.clear(); if (!current()) return;
                m_sync.close(); if (!current()) return;
                m_status = tr("Society storage is active in another app on this device."); emit stateChanged(); return;
            }
        }
    }
    reconcileManagedRelay(); if (!current()) return;
    if (!m_relayUrl.isEmpty() && !m_managedRelay) {
        m_automatic.setEnabled(false); if (!current()) return;
        if (m_nearby.active()) { m_nearby.clear(); if (!current()) return; }
        updateServerSession(); if (!current()) return;
        updateSynchronization(); return;
    }
    if (m_managedRelay) { updateServerSession(); if (!current()) return; }
#ifdef SOCIETY_DISABLE_SESSION_RESTORE
    if (qEnvironmentVariableIntValue("SOCIETY_TEST_ACCOUNT_DISCOVERY") != 1) return;
#else
    if (qEnvironmentVariableIntValue("SOCIETY_DISABLE_SESSION_RESTORE") == 1) return;
#endif
    if (!m_runtimeEnabled || m_suspended || !signedIn()) {
        m_nearby.clear(); if (current()) updateSynchronization(); return;
    }
    const auto session = m_account->manager()->loginSession().value("id").toString();
    if (session != m_discoverySession) {
        m_discoverySession = session; m_automatic.setEnabled(m_account->automaticPairingEnabled());
        if (!current()) return;
    }
    const auto credentials = m_account->pairingCredentials();
    const auto device = m_account->manager()->deviceInfo();
    const auto origin = m_account->manager()->serviceUrl().adjusted(QUrl::RemovePath | QUrl::RemoveQuery | QUrl::RemoveFragment | QUrl::RemoveUserInfo).toString();
    const auto scope = credentials.isEmpty() ? NearbyDevices::accountScope(origin, m_account->userId()) : credentials.value("scope").toString();
    const auto name = device.value("name").toString().isEmpty() ? QSysInfo::machineHostName() : device.value("name").toString();
    m_nearby.setIdentity(scope, device.value("id").toString(), name, device.value("type").toString(), hostModeAvailable());
    // A synchronous observer may have installed another account or run a
    // newer refresh; never apply this pass's credentials or host role to it.
    if (!current()) return;
    if (!hostModeAvailable()) {
        if (m_inspectionScope != scope) {
            m_inspectionScope = scope; m_containerStateKnown = false; refreshContainerState();
            if (!current()) return;
        }
        // Keep automatic host selection closed until the local binding is known.
        if (!m_containerStateKnown) {
            m_nearby.setCredentials({}, false, {}); if (current()) updateSynchronization(); return;
        }
    }
    const auto primary = accountHost();
    if (primary.isEmpty() || accountContainer().isEmpty()) {
        m_nearby.setCredentials({}, false, {}); if (current()) updateSynchronization(); return;
    }
    m_nearby.setCredentials(credentials, hostModeAvailable() && primary == device.value("id").toString()
        && accountContainer() == ([this] { const auto drive = iiSocietyContainer::SocietyDrive::open(m_container); return drive ? drive->identifier() : QString(); })()
        && m_mirror.isEmpty() && !m_container.isEmpty() && m_automatic.enabled(), primary);
    if (!current()) return;
    const auto saved = m_account->savedHostConnection();
    // Platform capability does not decide the current account role: another
    // desktop can follow the registered host while retaining its own package.
    if (primary != device.value("id").toString() && m_automatic.enabled()
        && !(m_localActive && m_local.connected()))
        m_nearby.resumeHost(primary, saved.value("routes").toArray());
    else m_nearby.resumeHost({}, {});
    if (current()) updateSynchronization();
}
void NetworkDriveController::updateSynchronization() {
    if (m_localActive && (m_local.connected() || m_local.hosting())
        && (!pairingAuthenticated() || accountHost().isEmpty()
            || (m_local.hosting() ? accountHost() != m_account->manager()->deviceInfo().value("id").toString()
                                 : !m_local.pairedDeviceIds().contains(accountHost())))) { m_local.stop(); }
    const bool lanReady = m_localActive && m_nearby.authenticated() && (m_local.connected() || m_local.hosting());
    const bool relayReady = m_peer.isReady() && signedIn() && m_peer.accountId() == m_account->manager()->account()->sub();
    if (!m_runtimeEnabled || m_suspended || !signedIn() || (!lanReady && !relayReady)) {
        m_syncHosts.clear(); invalidateHostConnection();
    }
    const bool photosActive = m_runtimeEnabled && !m_suspended && signedIn() && containerReady()
        && qEnvironmentVariableIntValue("SOCIETY_DISABLE_PHOTOS") != 1;
    if (localAccountDriveMismatch()) {
        // Keep local photos available without granting peers or creating account-scoped sync state.
        m_syncHosts.clear(); invalidateHostConnection();
        if (!m_namespace.isEmpty()) { m_namespace = {}; emit synchronizationChanged(); }
        m_photos->configure(m_container, photosActive);
        m_sync.close();
        return;
    }
    if (m_clientLease && !m_clientLease->isLocked()) {
        m_syncHosts.clear(); invalidateHostConnection();
        m_sync.close(); m_photos->configure(m_container, false); return;
    }
    if (!m_runtimeEnabled || m_suspended || !signedIn()) {
        if (!m_namespace.isEmpty()) { m_namespace = {}; emit synchronizationChanged(); }
        m_photos->configure(m_container, photosActive); m_sync.close(); return;
    }
    if (!lanReady && !relayReady) {
        m_photos->configure(m_container, photosActive);
        const bool awaitingRegisteredHost = m_desktopAccountReplicaEnabled && hostModeAvailable()
            && (accountHost().isEmpty() || desktopAccountReplica());
        if (m_mirror.isEmpty() && (!hostModeAvailable() || awaitingRegisteredHost || (!m_relayUrl.isEmpty() && m_mode == ClientMode))) {
            m_sync.close(); return;
        }
        // Network availability affects replication, never the host's authority.
        // Stable account identity survives expiry of short-lived LAN proofs;
        // this local scope grants no transport authentication or peer access.
        const auto scope = accountSyncScope();
        if (scope.isEmpty()) { m_sync.close(); return; }
        m_sync.open(m_container, scope); m_sync.setPeers({}, {}); return;
    }
    const auto scope = lanReady ? m_account->pairingCredentials().value("scope").toString() : accountSyncScope();
    QStringList authorized, hosts;
    if (lanReady) {
        for (const auto &id : m_local.pairedDeviceIds()) {
            if (!m_verifiedSyncPeers.contains(id)) continue;
            authorized.append(id); if (!m_local.hosting()) hosts.append(id);
        }
    }
    if (relayReady) {
        authorized.append(m_verifiedSyncPeers.values());
        for (const auto &value : m_peer.peers()) {
            const auto id = value.toObject().value("peerId").toString(); authorized.append(id);
            if (m_mode == ClientMode || desktopAccountReplica() || !m_mirror.isEmpty()) hosts.append(id);
        }
    }
    if (!hosting()) {
        const auto expected = accountHost();
        hosts = !expected.isEmpty() && !accountContainer().isEmpty() && hosts.contains(expected) ? QStringList{expected} : QStringList{};
        authorized = hosts;
    }
    m_syncHosts = hosts;
    if (!hosts.contains(m_validatedHost)) invalidateHostConnection();
    m_photos->configure(m_container, photosActive, authorized, hosts);
    m_sync.open(m_container, scope);
    if (hosting() && (!authorized.isEmpty() || (relayReady && m_accountSession)))
        m_sync.claimPrimaryHost(m_account->manager()->deviceInfo().value("id").toString());
    m_sync.setPeers(authorized, hosts, hosting() ? QString() : accountHost(), hosting() ? QString() : accountContainer());
}
void NetworkDriveController::refreshContainerState() {
    if (hostModeAvailable()) return;
    m_sync.inspectContainer(m_container, m_inspectionScope);
}
bool NetworkDriveController::containerReady() const {
    if (!hostModeAvailable())
        return signedIn() && m_mirror.value("scope").toString() == accountSyncScope()
            && m_mirror.value("host").toString() == accountHost()
            && m_mirror.value("container").toString() == accountContainer()
            && m_containerStateKnown && !m_containerIdentifier.isEmpty() && m_mirror.value("complete").toBool()
            && m_mirror.value("container").toString() == m_containerIdentifier;
    if (!m_mirror.isEmpty()) {
        const auto drive = iiSocietyContainer::SocietyDrive::open(m_container);
        return drive && m_mirror.value("complete").toBool() && m_mirror.value("container") == drive->identifier();
    }
    if (!m_relayUrl.isEmpty() && m_mode == ClientMode) return false;
    return hostModeAvailable() && !(m_localActive && !m_local.hosting() && m_local.connected());
}
void NetworkDriveController::invalidateHostConnection() {
    if (m_validatedHost.isEmpty()) return;
    m_validatedHost.clear();
    emit synchronizationChanged();
}
bool NetworkDriveController::hostConnectionReady() const {
    return hostModeAvailable() || (m_runtimeEnabled && !m_suspended && signedIn() && connected()
        && containerReady() && !m_validatedHost.isEmpty() && m_syncHosts.contains(m_validatedHost)
        && m_validatedHost == m_mirror.value("host").toString());
}
bool NetworkDriveController::reconnecting() const {
    // Replication's per-file busy pulses are not connection attempts.
    return !hostModeAvailable() && m_runtimeEnabled && !m_suspended && signedIn()
        && automaticPairingEnabled() && !hostConnectionReady()
        && (pairingAuthenticated() || !m_relayUrl.isEmpty());
}
QString NetworkDriveController::synchronizationStatus() const {
    if (!signedIn()) return tr("Sign in to connect to your account's Society host.");
    if (accountHost().isEmpty() || accountContainer().isEmpty()) return tr("Register a Society host drive with your account before syncing.");
    if (localAccountDriveMismatch()) return tr("This local container is different from the drive registered to your account. Device synchronization is unavailable.");
    const auto error = m_sync.errorString();
    if (error == "container_account_binding_mismatch") return tr("This container is linked to another account.");
    if (error == "insufficient_storage") return tr("Not enough free space to continue syncing.");
    if (error == "filename_normalization_collision") return tr("Rename files whose names differ only by case or Unicode form to continue syncing.");
    if (error == "native_sync_filesystem_unsupported_platform") return tr("Container sync is unavailable on this platform.");
    if (error == "namespace_authority_protocol_required") return tr("Update Society on the host to synchronize this namespace.");
    if (!error.isEmpty()) return tr("Container sync is waiting to retry.");
    if (m_sync.busy() && m_syncTotal > 0 && !m_syncPath.isEmpty())
        return tr("Syncing %1 (%2%)…").arg(m_syncPath.section('/', -1)).arg(m_syncDone * 100 / m_syncTotal);
    if (!containerReady()) return connected() ? tr("Preparing the host's Society drive on this device…")
        : tr("Connect to your desktop to mirror your Society drive.");
    if (m_sync.busy()) return tr("Syncing your container…");
    if (m_sync.available() && !connected()) return m_mirror.isEmpty()
        ? tr("Local changes are saved on this host. Replication resumes when devices connect.")
        : tr("Offline changes are waiting for the primary host.");
    if (m_sync.available()) return tr("Container sync is active.");
    return tr("Waiting for an account-verified device to sync.");
}
QString NetworkDriveController::accountHost() const {
    return signedIn() ? m_account->manager()->account()->societyContainerDrive().value("hostDeviceId").toString() : QString();
}
QString NetworkDriveController::accountContainer() const {
    return signedIn() ? m_account->manager()->account()->societyContainerDrive().value("containerId").toString() : QString();
}
NetworkDriveController::TransportSelection NetworkDriveController::transportSelection(TransportScope scope) const {
    TransportSelection selection;
    selection.transportScope = scope;
    selection.account = m_account;
    selection.hadAccount = !m_account.isNull();
    selection.accountRevision = m_accountSelectionRevision;
    selection.transportRevision = m_transportIntentRevision;
    selection.relayRevision = m_relayIntentRevision;
    selection.localRevision = m_localIntentRevision;
    selection.path = m_container;
    selection.scope = accountSyncScope();
    selection.host = accountHost();
    selection.container = accountContainer();
    selection.signedIn = signedIn();
    if (m_account) {
        selection.session = m_account->manager()->loginSession().value("id").toString();
        selection.device = m_account->manager()->deviceInfo().value("id").toString();
    }
    selection.relay = m_relayUrl;
    selection.managedRelay = m_managedRelay;
    selection.runtimeEnabled = m_runtimeEnabled;
    selection.suspended = m_suspended;
    selection.exiting = m_exitShutdown;
    return selection;
}
bool NetworkDriveController::transportSelectionIsCurrent(const TransportSelection &selection) const {
    if (selection.hadAccount && !selection.account) return false;
    const auto current = transportSelection(selection.transportScope);
    return current.account == selection.account && current.accountRevision == selection.accountRevision
        && current.transportRevision == selection.transportRevision
        && (selection.transportScope == TransportScope::Local || current.relayRevision == selection.relayRevision)
        && (selection.transportScope == TransportScope::Relay || current.localRevision == selection.localRevision)
        && current.path == selection.path && current.scope == selection.scope
        && current.host == selection.host && current.container == selection.container
        && current.session == selection.session && current.device == selection.device
        && current.signedIn == selection.signedIn && current.relay == selection.relay
        && current.managedRelay == selection.managedRelay && current.runtimeEnabled == selection.runtimeEnabled
        && current.suspended == selection.suspended && current.exiting == selection.exiting;
}
bool NetworkDriveController::localAccountDriveMismatch() const {
    if (!hostModeAvailable() || desktopAccountReplica() || !signedIn() || m_container.isEmpty() || accountContainer().isEmpty()) return false;
    const auto drive = iiSocietyContainer::SocietyDrive::open(m_container);
    return drive && drive->identifier() != accountContainer();
}
bool NetworkDriveController::desktopAccountReplica() const {
    return m_desktopAccountReplicaEnabled && hostModeAvailable() && signedIn() && !accountHost().isEmpty()
        && accountHost() != m_account->manager()->deviceInfo().value("id").toString();
}
void NetworkDriveController::setDesktopAccountReplicaEnabled(bool enabled) {
    if (m_desktopAccountReplicaEnabled == enabled) return;
    m_desktopAccountReplicaEnabled = enabled;
    updateManagedRelayDiscovery();
    m_sync.setMergeInitialLocalFiles(enabled);
    if (hostModeAvailable())
        m_sync.setContentPolicy(enabled ? iiSocietyHelper::Sync::Synchronizer::ContentPolicy::FullReplica
                                        : iiSocietyHelper::Sync::Synchronizer::ContentPolicy::MetadataFirst);
    updateSynchronization();
}
bool NetworkDriveController::pairingAuthenticated() const {
    return signedIn() && m_account->pairingCredentials().value("scope").toString() == accountSyncScope()
        && SocietyPairingCredentials::valid(m_account->pairingCredentials());
}
QString NetworkDriveController::accountSyncScope() const {
    return m_account ? m_account->storageScope() : QString();
}
QString NetworkDriveController::automaticPairingStatus() const {
    if (m_relayUrl.isEmpty()) return m_automatic.status();
    if (!m_serverEnabled) return tr("Automatic server connection is paused.");
    if (!signedIn()) return tr("Sign in to connect to your Society server.");
    if (m_mode == ClientMode && m_peer.peers().size() > 1 && m_mirror.isEmpty())
        return tr("More than one host is available. Keep one primary host online for the first synchronization.");
    return m_status;
}
bool NetworkDriveController::hostModeAvailable() const {
    return m_mode == HostMode;
}
// Reconcile account relay discovery on the controller's owning thread. A
// signed, reachable primary can use LAN without another account request; a
// merely advertised primary gets a bounded opportunity before WAN fallback.
// Suspension, logout and destruction cancel the runtime-owned delay.
void NetworkDriveController::updateManagedRelayDiscovery() {
    if (!m_account) { m_relayDiscoveryDelay.stop(); m_relayDiscoveryStarted = false; return; }
    const bool eligible = (m_desktopAccountReplicaEnabled || !hostModeAvailable())
        && m_runtimeEnabled && !m_suspended && !m_exitShutdown && signedIn();
    if (!eligible) {
        m_relayDiscoveryDelay.stop();
        if (m_relayDiscoveryStarted) m_account->setManagedRelayDiscoveryEnabled(this, false);
        m_relayDiscoveryStarted = false;
        return;
    }
    const bool hasRelay = !m_account->pairingCredentials().value("relayEndpoint").toString().trimmed().isEmpty();
    if (hasRelay) {
        m_relayDiscoveryDelay.stop();
        if (!m_relayDiscoveryStarted) {
            const QPointer<NetworkDriveController> alive(this);
            const QPointer<AccountController> account(m_account);
            m_relayDiscoveryStarted = true;
            const bool registered = account->setManagedRelayDiscoveryEnabled(this, true);
            if (alive && account == m_account && !registered) m_relayDiscoveryStarted = false;
        }
        return;
    }
    const auto host = accountHost();
    if (!host.isEmpty() && m_local.connected() && m_local.pairedDeviceIds().contains(host)) {
        m_relayDiscoveryDelay.stop();
        if (m_relayDiscoveryStarted) m_account->setManagedRelayDiscoveryEnabled(this, false);
        m_relayDiscoveryStarted = false;
        return;
    }
    if (m_relayDiscoveryStarted) return;
    bool primarySeen = false;
    for (const auto &value : m_nearby.devices()) {
        const auto device = value.toMap();
        if (!host.isEmpty() && device.value("id").toString() == host && device.value("verified").toBool()) {
            primarySeen = true; break;
        }
    }
    if (!m_relayDiscoveryDelay.isActive() || m_relayWaitingForLan != primarySeen) {
        m_relayWaitingForLan = primarySeen;
        m_relayDiscoveryDelay.start(primarySeen ? LanConnectionGraceMs : RelayFallbackDelayMs);
    }
}
void NetworkDriveController::setRuntimeEnabled(bool enabled) {
    if (m_exitShutdown) return;
    if (m_runtimeEnabled == enabled) return;
    m_runtimeEnabled = enabled;
    updateManagedRelayDiscovery();
    if (!enabled) {
        m_photos->configure(m_container, false);
        m_continuedSyncRequested = false; m_background.release(false);
        m_nearby.clear(); stopTransport();
        if (hostModeAvailable()) m_sync.closeAndWait();
        else { m_sync.closeAndWait(); m_clientLease.reset(); }
    } else {
        if (m_applicationState == Qt::ApplicationActive) m_continuedSyncRequested = true;
        m_automatic.setEnabled((m_relayUrl.isEmpty() || m_managedRelay) && (m_account ? m_account->automaticPairingEnabled() : true));
        updateDiscovery(); requestAccountPairingCredentials(); restartSession();
    }
}
void NetworkDriveController::setContainerPath(const QString &path) {
    // A signal emitted by cleanup may synchronously request another path.
    // Queue that request until the current observer returns so the older
    // transition cannot resume over a newer path or recursively close a lease.
    const QString requested = path;
    if (m_containerSelectionActive) { m_pendingContainerPath = requested; return; }
    if (requested == m_container) return;
    const QPointer<NetworkDriveController> alive(this);
    m_containerSelectionActive = true;
    m_pendingContainerPath = requested;
    const auto finish = qScopeGuard([alive] {
        if (alive) { alive->m_containerSelectionActive = false; alive->m_pendingContainerPath.clear(); }
    });
    bool cleanupStarted = false;
    for (;;) {
        const QString selected = m_pendingContainerPath;
        if (selected == m_container) {
            // An abandoned switch may already have stopped the old replica.
            // Reconcile the still-selected container before returning.
            if (!cleanupStarted) return;
            cleanupStarted = false;
            updateDiscovery();
            if (!alive) return;
            if (m_pendingContainerPath == selected) return;
            continue;
        }
        cleanupStarted = true;
        m_containerAccess.reset(); m_remote.reset();
        if (!alive) return;
        if (m_pendingContainerPath != selected) continue;
        m_containerBrowsing = false; cancelUploads();
        if (!alive) return;
        if (m_pendingContainerPath != selected) continue;
#if !defined(Q_OS_IOS) && !defined(Q_OS_ANDROID) && !defined(Q_OS_WASM) && !defined(SOCIETY_CLIENT_ONLY)
        m_generationHost.close();
        if (!alive) return;
        if (m_pendingContainerPath != selected) continue;
#endif
        if (m_clientLease) {
            m_sync.closeAndWait();
            if (!alive) return;
            if (m_pendingContainerPath != selected) continue;
            m_clientLease.reset();
        }
        const bool automatic = m_automatic.enabled();
        const auto accountSelection = m_accountSelectionRevision;
        m_namespace = {}; m_container = selected;
        m_syncHosts.clear();
        // Observers of host invalidation must not see the new path with the
        // previous container's cached mirror or readiness information.
        if (hostModeAvailable()) m_mirror = iiSocietyHelper::Sync::Replica::binding(selected);
        else {
            m_mirror = {}; m_containerIdentifier.clear(); m_primaryHost.clear();
            m_containerStateKnown = false;
        }
        invalidateHostConnection();
        if (!alive) return;
        if (m_pendingContainerPath != selected) continue;
        if (!hostModeAvailable()) refreshContainerState();
        if (!alive) return;
        if (m_pendingContainerPath != selected) continue;
        if (m_mode == HostMode || m_local.hosting()) {
            if (m_localActive) disconnectSessionImpl(false); else restartSession();
            if (!alive) return;
        }
        // A transport reset temporarily disables automatic pairing. Restore
        // its earlier value before another path, unless the account changed.
        if (m_accountSelectionRevision == accountSelection) m_automatic.setEnabled(automatic);
        if (!alive) return;
        if (m_pendingContainerPath != selected) continue;
        emit configurationChanged();
        if (!alive) return;
        if (m_pendingContainerPath != selected) continue;
        emit synchronizationChanged();
        if (!alive) return;
        if (m_pendingContainerPath != selected) continue;
        updateDiscovery();
        if (!alive) return;
        if (m_pendingContainerPath == selected) return;
    }
}
void NetworkDriveController::setRelayUrl(const QUrl &url) {
    if (url == m_relayUrl) return;
    if (!url.isEmpty() && !validServerUrl(url)) { fail(tr("Use a secure wss:// Society server address.")); return; }
    // A changed destination must not receive the previous session implicitly.
    ++m_transportIntentRevision;
    const QPointer<NetworkDriveController> alive(this);
    const auto selection = transportSelection();
    disconnectSessionImpl(true);
    if (!alive || !alive->transportSelectionIsCurrent(selection)) return;
    m_relayUrl = url; m_managedRelay = false; emit configurationChanged();
}
bool NetworkDriveController::validServerUrl(const QUrl &url) {
    return url.isValid() && !url.host().isEmpty() && url.port() != 0 && url.toEncoded().size() <= 2048
        && url.userInfo().isEmpty() && !url.hasQuery() && !url.hasFragment()
        && (url.scheme() == "wss" || (url.scheme() == "ws" && QHostAddress(url.host()).isLoopback()));
}
QUrl NetworkDriveController::managedRelayUrl(const QUrl &accountOrigin, const QString &endpoint) {
    static const QRegularExpression pathPattern(QStringLiteral("\\A/(?:[A-Za-z0-9_-]+/)*[A-Za-z0-9_-]+\\z"));
    static const QRegularExpression dnsPattern(QStringLiteral("\\A[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?(?:\\.[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?)+\\z"));
    if (endpoint.toUtf8().size() > 2048 || !accountOrigin.isValid() || accountOrigin.host().isEmpty() || !accountOrigin.userInfo().isEmpty()
        || (accountOrigin.scheme() != "https" && !(accountOrigin.scheme() == "http" && QHostAddress(accountOrigin.host()).isLoopback()))) return {};
    QUrl relay;
    if (endpoint.startsWith('/')) {
        if (endpoint.toUtf8().size() > 256 || !pathPattern.match(endpoint).hasMatch()) return {};
        relay = accountOrigin.adjusted(QUrl::RemovePath | QUrl::RemoveQuery | QUrl::RemoveFragment | QUrl::RemoveUserInfo);
        relay.setScheme(accountOrigin.scheme() == "https" ? "wss" : "ws"); relay.setPath(endpoint);
    } else {
        relay = QUrl(endpoint, QUrl::StrictMode);
        const auto authority = accountOrigin.host().toLower(), target = relay.host().toLower();
        if (accountOrigin.scheme() != "https" || relay.scheme() != "wss" || !dnsPattern.match(authority).hasMatch()
            || !dnsPattern.match(target).hasMatch() || (target != authority && !target.endsWith(QStringLiteral(".") + authority))
            || relay.path().toUtf8().size() > 256 || !pathPattern.match(relay.path()).hasMatch()) return {};
    }
    return validServerUrl(relay) ? relay : QUrl{};
}
bool NetworkDriveController::configureServer(const QUrl &url) {
    if (!url.isEmpty() && !validServerUrl(url)) { fail(tr("Use a secure wss:// Society server address without credentials or a query.")); return false; }
    if (!signedIn()) { fail(tr("Sign in before configuring your Society server.")); return false; }
    const QJsonObject configuration = url.isEmpty() ? QJsonObject{} : QJsonObject{{"url", url.toString()}};
    if (!m_account->setServerConfiguration(configuration)) { fail(tr("Account settings are still loading. Try again shortly.")); return false; }
    m_automatic.setEnabled(false); m_nearby.clear();
    m_session = {}; m_accountSession = false; stopTransport();
    m_relayUrl = url; m_serverEnabled = !url.isEmpty(); m_managedRelay = false;
    m_account->setAutomaticPairingEnabled(true);
    m_automatic.setEnabled(url.isEmpty());
    emit configurationChanged(); emit discoveryChanged();
    updateDiscovery(); return true;
}
void NetworkDriveController::restoreServerConfiguration() {
    if (!signedIn()) return;
    const QPointer<NetworkDriveController> alive(this);
    const QPointer<AccountController> account(m_account);
    const auto selection = m_accountSelectionRevision;
    const auto current = [alive, account, selection] {
        return alive && account && account->signedIn() && alive->m_account == account
            && alive->m_accountSelectionRevision == selection;
    };
    const auto configuration = account->serverConfiguration();
    if (configuration.isEmpty()) { reconcileManagedRelay(); return; }
    const QUrl url(configuration.value("url").toString());
    if (!configuration.isEmpty() && !validServerUrl(url)) { fail(tr("The saved Society server address is invalid.")); return; }
    m_relayUrl = url; m_managedRelay = false;
    m_serverEnabled = !url.isEmpty() && m_account->automaticPairingEnabled();
    if (!url.isEmpty()) {
        // Older versions persisted a role choice. Keep the address and remove
        // that obsolete choice; this build's platform is the role authority.
        if (configuration.contains("host")) {
            auto migrated = configuration; migrated.remove("host");
            account->setServerConfiguration(migrated); if (!current()) return;
        }
        m_automatic.setEnabled(false); if (!current()) return;
        m_nearby.clear(); if (!current()) return;
    }
    emit configurationChanged(); if (!current()) return;
    emit discoveryChanged();
}
void NetworkDriveController::reconcileManagedRelay() {
    if (!signedIn() || !m_account->serverConfiguration().isEmpty()) return;
    const QPointer<NetworkDriveController> alive(this);
    const QPointer<AccountController> account(m_account);
    const auto selection = m_accountSelectionRevision, discovery = m_discoveryRevision;
    const auto current = [alive, account, selection, discovery] {
        return alive && account && account->signedIn() && alive->m_account == account
            && alive->m_accountSelectionRevision == selection && alive->m_discoveryRevision == discovery;
    };
    // Only a valid account-issued pairing record can nominate a path, and
    // managedRelayUrl resolves it against the already authenticated origin.
    const auto proof = m_account->pairingCredentials();
    const auto url = pairingAuthenticated() ? managedRelayUrl(m_account->manager()->serviceUrl(), proof.value("relayEndpoint").toString()) : QUrl{};
    if (!m_managedRelay && (!m_relayUrl.isEmpty() || url.isEmpty())) return;
    if (m_managedRelay && url == m_relayUrl) {
        m_serverEnabled = m_account->automaticPairingEnabled(); return;
    }
    m_managedRelay = !url.isEmpty(); m_relayUrl = url;
    m_serverEnabled = m_managedRelay && m_account->automaticPairingEnabled();
    m_accountSession = false; m_session = {};
    m_peer.stop(); if (!current()) return;
    emit configurationChanged(); if (!current()) return;
    emit discoveryChanged();
}
void NetworkDriveController::updateServerSession() {
    if (!m_serverEnabled || !m_runtimeEnabled || m_suspended || !signedIn() || m_account->busy() || !validServerUrl(m_relayUrl)) return;
    const auto credential = m_managedRelay ? m_account->managedRelayCredential(m_relayUrl) : m_account->relayCredential();
    if (credential.isEmpty()) { fail(tr("Refresh your account session to connect to your Society server.")); return; }
    const auto device = m_account->manager()->deviceInfo();
    const auto id = device.value("id").toString();
    if (m_accountSession && m_session.relayUrl == m_relayUrl && m_session.credential == credential && m_session.peerId == id) return;
    iiWebServer::PeerOptions options;
    options.relayUrl = m_relayUrl; options.credential = credential; options.peerId = id;
    options.name = device.value("name").toString().left(128);
    if (options.name.isEmpty()) options.name = QSysInfo::machineHostName().left(128);
    startSessionImpl(options, true);
}
void NetworkDriveController::connectSession() {
    if (!m_relayUrl.isEmpty()) configureServer(m_relayUrl);
    else if (hostModeAvailable() && m_mode == HostMode) startLocalHost();
    else fail(tr("Select this device on your desktop or scan its QR code to connect."));
}
bool NetworkDriveController::startLocalHost(bool automatic) {
    const bool localOnly = automatic && m_managedRelay;
    if (localOnly) ++m_localIntentRevision; else ++m_transportIntentRevision;
    const auto drive = iiSocietyContainer::SocietyDrive::open(m_container);
    if (!pairingAuthenticated() || accountHost() != m_account->manager()->deviceInfo().value("id").toString()
        || !drive || accountContainer() != drive->identifier()) { fail(tr("Sign in and register this host drive with your account before pairing.")); return false; }
    if (!m_runtimeEnabled || m_suspended) return false;
    const QPointer<NetworkDriveController> alive(this);
    const auto selection = transportSelection(localOnly ? TransportScope::Local : TransportScope::All);
    if (!automatic) {
        pauseAutomaticPairing(false);
        if (!alive || !alive->transportSelectionIsCurrent(selection)) return false;
    }
    if (!hostModeAvailable()) { fail(tr("Only desktop Society can host Files.")); return false; }
    if (!m_mirror.isEmpty()) { fail(tr("This device mirrors its primary Society host.")); return false; }
    if (m_local.hosting()) return true;
    if (automatic && m_managedRelay) stopAutomaticLocalTransport();
    else if (automatic) { m_session = {}; m_accountSession = false; stopTransport(); }
    else disconnectSessionImpl(false);
    if (!alive || !alive->transportSelectionIsCurrent(selection) || !alive->pairingAuthenticated()
        || (automatic && !alive->m_automatic.enabled()) || !alive->m_mirror.isEmpty()) return false;
    QString error; m_storage = iiSocietyContainer::SharedStorage::open(m_container, &error);
    if (!m_storage) { fail(error.isEmpty() ? tr("Open a Society container before pairing.") : error); return false; }
    const auto files = iiSocietyHelper::Sync::uploadingFilesHandler(m_storage->drive().rootPath(),
        iiSocietyHelper::Sync::filesHandler(m_storage->drive().rootPath()));
    const auto bindAddress = iiWebServer::Address::parse(m_localBindAddress.toString().toStdString());
    if (!bindAddress) { fail(tr("The local listen address is invalid.")); return false; }
    m_localActive = true;
    const auto id = m_nearby.active() ? m_nearby.deviceId() : m_account ? m_account->manager()->deviceInfo().value("id").toString() : QUuid::createUuid().toString(QUuid::WithoutBraces);
    const auto requestGeneration = ++m_localHostRequestGeneration;
    const bool started = m_local.startHost(id, m_nearby.active() ? m_nearby.deviceName() : QSysInfo::machineHostName(),
        [this, files, selection, requestGeneration](const auto &peer, const auto &payload) {
            // Account and container changes can emit direct signals before
            // updateDiscovery closes this listener. Recheck the authority of
            // the captured file handler even during a nested event loop. Relay
            // changes alone must not revoke an otherwise valid LAN route.
            const auto current = transportSelection(TransportScope::Local);
            const bool sameAuthority = current.signedIn && current.account && current.account == selection.account
                && current.accountRevision == selection.accountRevision && current.path == selection.path
                && current.scope == selection.scope && current.host == selection.host
                && current.container == selection.container && current.session == selection.session
                && current.device == selection.device && current.host == current.device;
            if (m_localHostRequestGeneration != requestGeneration || m_retiringLocalHostGenerations.contains(requestGeneration) || !sameAuthority
                || !current.runtimeEnabled || current.suspended || current.exiting
                || !m_localActive || !m_mirror.isEmpty() || !pairingAuthenticated()
                || !m_storage || current.container != m_storage->drive().identifier() || !m_storage->drive().isReady())
                return QJsonObject{{"ok", false}, {"error", "account_host_mismatch"}};
            if (payload.value("op") == "society.generation") return handleGeneration(peer, payload);
            if (payload.value("op") == "society.sync") return m_sync.handle(peer, payload);
            if (payload.value("op") == "society.photos") return m_photos->handle(peer, payload);
            return files(peer, payload);
        },
        m_localBindAddress.isLoopback() ? QStringList{m_localBindAddress.toString()} : QStringList{}, *bindAddress);
    return alive && alive->transportSelectionIsCurrent(selection) && started;
}
bool NetworkDriveController::joinLocalHost(const QString &qr, bool automatic) {
    const bool localOnly = automatic && m_managedRelay;
    if (localOnly) ++m_localIntentRevision; else ++m_transportIntentRevision;
    const QPointer<NetworkDriveController> alive(this);
    const auto selection = transportSelection(localOnly ? TransportScope::Local : TransportScope::All);
    iiWebServer::LanLink link;
    if (!pairingAuthenticated() || accountHost().isEmpty() || accountContainer().isEmpty()
        || !iiWebServer::LanLink::decode(qr, &link) || link.hostId != accountHost()) {
        stopTransport();
        if (alive && alive->transportSelectionIsCurrent(selection))
            fail(tr("This QR code is not the host registered to your signed-in account."));
        return false;
    }
    if (!m_runtimeEnabled || m_suspended) return false;
    if (automatic && m_managedRelay) stopAutomaticLocalTransport();
    else if (automatic) { m_session = {}; m_accountSession = false; stopTransport(); }
    else disconnectSessionImpl(false);
    if (!alive || !alive->transportSelectionIsCurrent(selection) || !alive->pairingAuthenticated()
        || (automatic && !alive->m_automatic.enabled())) return false;
    // Joining a primary host changes the transport, never the device role.
    m_localActive = true;
    const auto id = m_nearby.active() ? m_nearby.deviceId() : m_account ? m_account->manager()->deviceInfo().value("id").toString() : QUuid::createUuid().toString(QUuid::WithoutBraces);
    const bool joined = m_local.join(qr, id, m_nearby.active() ? m_nearby.deviceName() : QSysInfo::machineHostName());
    return alive && alive->transportSelectionIsCurrent(selection) && joined;
}
bool NetworkDriveController::startSession(iiWebServer::PeerOptions options) {
    return startSessionImpl(std::move(options), false);
}
bool NetworkDriveController::startSessionImpl(iiWebServer::PeerOptions options, bool accountSession) {
    const bool managed = accountSession && m_managedRelay;
    if (managed) ++m_relayIntentRevision; else ++m_transportIntentRevision;
    const QPointer<NetworkDriveController> alive(this);
    const auto selection = transportSelection(managed ? TransportScope::Relay : TransportScope::All);
    if (managed) { ++m_relayHostRequestGeneration; m_peer.stop(); } else stopTransport();
    if (!alive || !alive->transportSelectionIsCurrent(selection)) return false;
    if (!m_peer.requireDeviceBinding(managed)) { fail(tr("The account connection is still active.")); return false; }
    if (!signedIn() || accountHost().isEmpty() || accountContainer().isEmpty()) { fail(tr("Register a Society host drive with your account before connecting.")); return false; }
    // Retain transport settings for reconnects. The fixed platform role
    // overrides caller-supplied hosting flags.
    m_session = options; m_accountSession = accountSession;
    if (m_suspended || !m_runtimeEnabled) {
        m_status = tr("Device connection paused."); emit stateChanged();
        return alive && alive->transportSelectionIsCurrent(selection);
    }
    // A desktop can host only its own account-registered container. Another
    // desktop joins the relay as a client while retaining its local container.
    const bool host = hostModeAvailable() && m_mirror.isEmpty()
        && accountHost() == m_account->manager()->deviceInfo().value("id").toString();
    if (host) {
        const auto drive = iiSocietyContainer::SocietyDrive::open(m_container);
        if (accountHost() != m_account->manager()->deviceInfo().value("id").toString() || !drive || accountContainer() != drive->identifier()) {
            fail(tr("This drive is not the host registered to your account.")); return false;
        }
        if (m_container.isEmpty()) { fail(tr("Open a Society container to host files.")); return false; }
        QString error;
        m_storage = iiSocietyContainer::SharedStorage::open(m_container, &error);
        if (!m_storage) { fail(error); return false; }
        if (accountSession) {
            const auto certificatePath = qEnvironmentVariable("SOCIETY_HOST_CERTIFICATE");
            const auto keyPath = qEnvironmentVariable("SOCIETY_HOST_KEY");
            options.localHostingEnabled = !certificatePath.isEmpty() || !keyPath.isEmpty();
            if (options.localHostingEnabled) {
                options.localTls.policy.identity.certificate_chain_file = certificatePath.toStdString();
                options.localTls.policy.identity.private_key_file = keyPath.toStdString();
                const auto identity = ii::network::TlsContext::server(options.localTls);
                if (!identity) { fail(tr("The host TLS identity is unavailable or invalid.")); return false; }
            }
        }
    }
    options.service = "com.iisacc.society.files";
    options.hostFiles = host;
    if (!host) options.localHostingEnabled = false;
    options.metadata = m_storage ? QJsonObject{{"containerId", m_storage->drive().identifier()}, {"section", "files"}} : QJsonObject();
    options.metadata.insert("deviceId", options.peerId);
    const auto files = m_storage ? iiSocietyHelper::Sync::uploadingFilesHandler(m_storage->drive().rootPath(),
        iiSocietyHelper::Sync::filesHandler(m_storage->drive().rootPath())) : iiWebServer::RequestHandler();
    m_status = tr("Connecting to your devices…"); emit entriesChanged();
    if (!alive || !alive->transportSelectionIsCurrent(selection)) return false;
    const auto requestGeneration = ++m_relayHostRequestGeneration;
    const bool ok = m_peer.start(options, [this, files, selection, requestGeneration](const QString &peer, const QJsonObject &request) {
        // A stop or account transition can notify direct observers before the
        // old peer closes. Keep its captured file handler tied to the exact
        // authority and selected storage that started this relay route.
        const QPointer<NetworkDriveController> alive(this);
        const auto authorized = [alive, selection, requestGeneration] {
            if (!alive || alive->m_relayHostRequestGeneration != requestGeneration
                || alive->m_retiringRelayHostGenerations.contains(requestGeneration)) return false;
            const auto current = alive->transportSelection(TransportScope::Relay);
            return current.signedIn && current.account && current.account == selection.account
                && current.accountRevision == selection.accountRevision && current.path == selection.path
                && current.scope == selection.scope && current.host == selection.host
                && current.container == selection.container && current.session == selection.session
                && current.device == selection.device && current.host == current.device
                && current.relay == selection.relay && current.managedRelay == selection.managedRelay
                && current.runtimeEnabled && !current.suspended && !current.exiting
                && alive->m_mirror.isEmpty() && alive->m_storage
                && current.container == alive->m_storage->drive().identifier() && alive->m_storage->drive().isReady()
                && alive->m_peer.accountId() == current.account->manager()->account()->sub();
        };
        if (!authorized()) return QJsonObject{{"ok", false}, {"error", "account_mismatch"}};
        if (request.value("op") == "society.generation") return handleGeneration(peer, request);
        if (request.value("op") == "society.sync" || request.value("op") == "society.photos") {
            // The relay transport has already authenticated and isolated the
            // caller's principal; client IDs need not appear in the host list.
            if (signedIn() && m_peer.accountId() == m_account->manager()->account()->sub()) {
                m_verifiedSyncPeers.insert(peer); updateSynchronization();
            }
            if (!authorized()) return QJsonObject{{"ok", false}, {"error", "account_mismatch"}};
            return request.value("op") == "society.photos" ? m_photos->handle(peer, request) : m_sync.handle(peer, request);
        }
        return files ? files(peer, request) : QJsonObject{{"ok", false}, {"error", "container_unavailable"}};
    });
    if (!alive || !alive->transportSelectionIsCurrent(selection)) return false;
    if (!ok) { fail(m_peer.errorString()); return false; }
    emit stateChanged();
    return alive && alive->transportSelectionIsCurrent(selection);
}
void NetworkDriveController::restartSession() {
    if (m_accountSession) {
        if (!signedIn() || m_session.credential.isEmpty()) return;
        auto options = m_session; options.credential = m_managedRelay ? m_account->managedRelayCredential(m_relayUrl) : m_account->relayCredential();
        if (!options.credential.isEmpty()) startSessionImpl(options, true);
    } else if (!m_session.credential.isEmpty()) startSessionImpl(m_session, false);
    else updateServerSession();
}
void NetworkDriveController::stopAutomaticLocalTransport() {
    if (!m_managedRelay) { stopTransport(); return; }
    // LAN discovery can come and go independently of the account relay. Cancel
    // outstanding replication requests, then let the remaining route retry.
    // Direct observers may replace the account or package during cancellation.
    const QPointer<NetworkDriveController> alive(this);
    const auto retired = m_localHostRequestGeneration;
    m_retiringLocalHostGenerations.append(retired);
    const auto releaseRetirement = qScopeGuard([alive, retired] {
        if (alive) alive->m_retiringLocalHostGenerations.removeOne(retired);
    });
    const auto selection = transportSelection(TransportScope::Local);
    m_sync.close(); if (!alive || !alive->transportSelectionIsCurrent(selection)) return;
    m_localActive = false; ++m_localHostRequestGeneration; m_local.stop();
    if (!alive || !alive->transportSelectionIsCurrent(selection)) return;
    updateSynchronization(); if (!alive || !alive->transportSelectionIsCurrent(selection)) return;
    emit stateChanged(); if (alive && alive->transportSelectionIsCurrent(selection)) emit hostsChanged();
}
void NetworkDriveController::stopTransport() {
    // Any direct observer can select a new account, container, relay or runtime
    // while cleanup is notifying it. The earlier teardown must not close the
    // replacement transport, even when the borrowed account pointer is equal.
    const QPointer<NetworkDriveController> alive(this);
    const auto retiredLocal = m_localHostRequestGeneration, retiredRelay = m_relayHostRequestGeneration;
    m_retiringLocalHostGenerations.append(retiredLocal); m_retiringRelayHostGenerations.append(retiredRelay);
    const auto releaseRetirement = qScopeGuard([alive, retiredLocal, retiredRelay] {
        if (!alive) return;
        alive->m_retiringLocalHostGenerations.removeOne(retiredLocal);
        alive->m_retiringRelayHostGenerations.removeOne(retiredRelay);
    });
    const auto selection = transportSelection();
    const auto current = [alive, selection] { return alive && alive->transportSelectionIsCurrent(selection); };
    m_syncHosts.clear(); invalidateHostConnection();
    if (!current()) return;
#if !defined(Q_OS_IOS) && !defined(Q_OS_ANDROID) && !defined(Q_OS_WASM) && !defined(SOCIETY_CLIENT_ONLY)
    // A reconnect or credential refresh must not discard an accepted job.
    if (!signedIn() || !m_runtimeEnabled || m_mode != HostMode) m_generationHost.close();
    if (!current()) return;
#endif
    m_photos->configure(m_container, m_runtimeEnabled && !m_suspended && containerReady()
        && qEnvironmentVariableIntValue("SOCIETY_DISABLE_PHOTOS") != 1);
    if (!current()) return;
    emit transportStopped();
    if (!current()) return;
    m_sync.close(); if (!current()) return;
    m_verifiedSyncPeers.clear(); m_containerAccess.reset();
    m_remote.reset(); if (!current()) return;
    m_containerBrowsing = false; cancelUploads(); if (!current()) return;
    m_storage.reset(); m_localActive = false;
    ++m_localHostRequestGeneration; m_local.stop(); if (!current()) return;
    ++m_relayHostRequestGeneration; m_peer.stop(); if (!current()) return;
    emit entriesChanged(); if (!current()) return;
    emit hostsChanged();
}
QJsonObject NetworkDriveController::handleGeneration(const QString &peer, const QJsonObject &request) {
#if !defined(Q_OS_IOS) && !defined(Q_OS_ANDROID) && !defined(Q_OS_WASM) && !defined(SOCIETY_CLIENT_ONLY)
    const bool authorized = signedIn() && ((m_localActive && m_nearby.authenticated()
        && m_local.pairedDeviceIds().contains(peer) && m_verifiedSyncPeers.contains(peer))
        || (m_peer.isReady() && m_peer.accountId() == m_account->manager()->account()->sub()));
    if (!authorized || !hosting() || !m_runtimeEnabled || m_suspended || !m_mirror.isEmpty())
        return {{"ok", false}, {"error", "generation_host_not_authorized"}};
    if (!m_generationHost.open(m_container)) return {{"ok", false}, {"error", "generation_container_unavailable"}};
    return m_generationHost.handle(peer, request);
#else
    Q_UNUSED(peer); Q_UNUSED(request);
    return {{"ok", false}, {"error", "generation_host_unavailable_on_mobile"}};
#endif
}
void NetworkDriveController::pauseAutomaticPairing(bool remember) {
    m_serverEnabled = false;
    m_automatic.setEnabled(false);
    if (remember && m_account && signedIn()) m_account->setAutomaticPairingEnabled(false);
}
void NetworkDriveController::resumeAutomaticPairing() {
    m_serverEnabled = !m_relayUrl.isEmpty();
    m_automatic.setEnabled(m_relayUrl.isEmpty() || m_managedRelay);
    if (m_account && signedIn()) m_account->setAutomaticPairingEnabled(true);
    updateDiscovery();
    if (!m_relayUrl.isEmpty() && !connected()) restartSession();
    emit discoveryChanged();
}
void NetworkDriveController::disconnectSession() { ++m_transportIntentRevision; disconnectSessionImpl(true); }
void NetworkDriveController::disconnectSessionImpl(bool remember) {
    const QPointer<NetworkDriveController> alive(this);
    const auto retiredLocal = m_localHostRequestGeneration, retiredRelay = m_relayHostRequestGeneration;
    m_retiringLocalHostGenerations.append(retiredLocal); m_retiringRelayHostGenerations.append(retiredRelay);
    const auto releaseRetirement = qScopeGuard([alive, retiredLocal, retiredRelay] {
        if (!alive) return;
        alive->m_retiringLocalHostGenerations.removeOne(retiredLocal);
        alive->m_retiringRelayHostGenerations.removeOne(retiredRelay);
    });
    const auto selection = transportSelection();
    const auto current = [alive, selection] { return alive && alive->transportSelectionIsCurrent(selection); };
#if !defined(Q_OS_IOS) && !defined(Q_OS_ANDROID) && !defined(Q_OS_WASM) && !defined(SOCIETY_CLIENT_ONLY)
    m_generationHost.close();
    if (!current()) return;
#endif
    m_serverEnabled = false;
    m_continuedSyncRequested = false; m_background.release(false);
    if (!current()) return;
    if (remember) pauseAutomaticPairing(); else m_automatic.setEnabled(false);
    if (!current()) return;
    m_nearby.cancel();
    if (!current()) return;
    m_session = {}; m_accountSession = false; stopTransport();
    if (!current()) return;
    m_status = tr("Disconnected."); emit stateChanged();
}
void NetworkDriveController::fail(const QString &message) {
    m_status = message; emit stateChanged();
}
void NetworkDriveController::refresh() {
    if (m_localActive) {
        if (!m_remote.host().isEmpty()) {
            if (m_containerBrowsing) browseContainer(m_remote.host(), m_remote.path());
            else browse(m_remote.host(), m_remote.path());
        }
        emit hostsChanged();
    }
    if (m_peer.isReady()) m_peer.refreshPeers();
}
QString NetworkDriveController::request(const QString &host, const QJsonObject &payload) {
    if (!signedIn() || (!hosting() && host != accountHost())) return {};
    if (m_localActive && m_local.connected() && m_local.pairedDeviceIds().contains(host) && pairingAuthenticated())
        return m_local.request(host, payload);
    return m_peer.isReady() ? m_peer.request(host, payload) : QString{};
}
void NetworkDriveController::browse(const QString &host, const QString &path, const QString &cursor) {
    if (m_remote.busy()) return;
    // Files-only and full-container listings have separate cursor authorities,
    // even when the same device and path happen to be selected in both.
    const bool changedNamespace = m_containerBrowsing;
    m_containerAccess.reset(); m_containerBrowsing = false;
    m_remote.browse(host, path, changedNamespace ? QString() : cursor);
}
void NetworkDriveController::browseContainer(const QString &host, const QString &path, const QString &cursor) {
    if (m_remote.busy() || !signedIn() || host != accountHost()) return;
    const bool changedNamespace = !m_containerBrowsing;
    if (changedNamespace) m_containerAccess.reset();
    m_containerBrowsing = true;
    m_remote.browse(host, path, changedNamespace ? QString() : cursor);
}
void NetworkDriveController::download(const QString &path, const QUrl &destination) {
    QString error;
    const auto storage = m_container.isEmpty() ? std::nullopt
        : iiSocietyContainer::SharedStorage::open(m_container, &error, true);
    if (!storage) { fail(tr("Open a Society container before saving files.")); return; }
    const auto files = storage->filePath(iiSocietyContainer::StoreSection::Files, {}, &error);
    const auto target = QDir::cleanPath(destination.toLocalFile());
    const auto relative = QDir(files).relativeFilePath(target);
    const auto checked = files.isEmpty() ? QString{}
        : storage->filePath(iiSocietyContainer::StoreSection::Files, relative, &error);
    if (!destination.isLocalFile() || !QDir::isAbsolutePath(target) || checked.isEmpty()
        || checked != target || target == files || QFileInfo(target).isDir()) {
        fail(tr("Save downloaded files inside this container's Files.")); return;
    }
    if (QFileInfo::exists(checked)) { fail(tr("Downloaded files cannot replace an existing file.")); return; }
    // The final publication must also reject a file created after this check.
    m_remote.downloadNew(path, QUrl::fromLocalFile(checked));
}
void NetworkDriveController::downloadToFiles(const QString &path) {
    if (m_remote.busy()) return;
    QString error;
    const auto storage = m_container.isEmpty() ? std::nullopt
        : iiSocietyContainer::SharedStorage::open(m_container, &error, true);
    if (!storage) { fail(tr("Open a Society container before saving files.")); return; }
    const auto name = QFileInfo(path).fileName();
    if (name.isEmpty()) { fail(tr("Choose a file to save in Files.")); return; }
    auto target = storage->filePath(iiSocietyContainer::StoreSection::Files, name, &error);
    const QFileInfo nameInfo(name);
    const auto suffix = nameInfo.completeSuffix();
    for (int copy = 2; !target.isEmpty() && QFileInfo::exists(target); ++copy) {
        const auto copyName = nameInfo.baseName() + QStringLiteral(" (%1)").arg(copy)
            + (suffix.isEmpty() ? QString{} : "." + suffix);
        target = storage->filePath(iiSocietyContainer::StoreSection::Files, copyName, &error);
    }
    if (target.isEmpty()) { fail(error); return; }
    download(path, QUrl::fromLocalFile(target));
}
void NetworkDriveController::response(const QString &id, const QJsonObject &result, const QString &transport) {
    m_sync.receive(id, result); m_containerAccess.receive(id, result, transport); m_remote.receive(id, result, transport); m_upload.receive(id, result, transport);
    m_photos->receive(id, result);
}
bool NetworkDriveController::uploadFiles(const QString &host, const QStringList &files) {
    if (uploading() || host.isEmpty() || files.isEmpty() || files.size() > 64) return false;
    QString error;
    const auto storage = m_container.isEmpty() ? std::nullopt
        : iiSocietyContainer::SharedStorage::open(m_container, &error, true);
    if (!storage) { fail(tr("Open a Society container before sending files.")); return false; }
    const auto root = storage->filePath(iiSocietyContainer::StoreSection::Files, {}, &error);
    QStringList checked;
    for (const auto &file : files) {
        const auto target = QDir::cleanPath(file);
        const auto relative = QDir(root).relativeFilePath(target);
        const auto confined = root.isEmpty() || relative.startsWith("../") ? QString{}
            : storage->filePath(iiSocietyContainer::StoreSection::Files, relative, &error);
        const QFileInfo info(target);
        if (confined.isEmpty() || confined != target || target == root || !info.isFile() || info.isSymLink()) {
            fail(tr("Only files in this container's Files can be sent.")); return false;
        }
        checked << target;
    }
    m_uploadHost = host; m_uploadQueue = checked; m_uploadSent = 0;
    startNextUpload();
    return true;
}
void NetworkDriveController::startNextUpload() {
    if (m_upload.busy() || m_uploadQueue.isEmpty()) return;
    const auto file = m_uploadQueue.takeFirst();
    if (!m_upload.upload(m_uploadHost, file, QFileInfo(file).fileName())) {
        m_uploadQueue.clear(); fail(tr("This file cannot be sent to the device.")); return;
    }
    emit stateChanged();
}
void NetworkDriveController::cancelUploads() { m_uploadQueue.clear(); m_upload.cancel(); }
