#include "NativeBackendConnection.h"
#include <algorithm>
#include <utility>

#if defined(SOCIETY_NATIVE_QT_LOCAL)
#include "Shared/LocalBackendPeer.h"
#include <QCoreApplication>
#include <QLocalSocket>
#elif !defined(_WIN32)
#include <unistd.h>
#endif

namespace society::native {
struct NativeBackendConnection::State {
    State(ii::runtime::EventLoop &loop, NativeBackendConnection *owner, PeerVerifier verifier)
#if defined(SOCIETY_NATIVE_QT_LOCAL)
        : owner(owner), verifier(std::move(verifier)) { (void)loop; }
    QLocalSocket socket;
#else
        : socket(loop), owner(owner), verifier(std::move(verifier)) {}
    ii::network::LocalSocket socket;
#endif
    NativeBackendConnection *owner;
    PeerVerifier verifier;
    BackendFrames frames;
    bool authenticated = false;
};

NativeBackendConnection::NativeBackendConnection(ii::runtime::EventLoop &loop, PeerVerifier verifier)
    : m_state(std::make_shared<State>(loop, this, std::move(verifier)))
{
    if (!m_state->verifier) {
        m_state->verifier = [](const auto &credentials) {
#if defined(SOCIETY_NATIVE_QT_LOCAL)
            // The OS peer check is mandatory and runs before this hook. The
            // iiNetwork credential type does not represent Windows SIDs.
            (void)credentials;
            return true;
#elif defined(_WIN32)
            (void)credentials;
            return false;
#else
            return credentials && credentials->user && *credentials->user == static_cast<std::uint64_t>(geteuid());
#endif
        };
    }
    std::weak_ptr<State> weak = m_state;
#if defined(SOCIETY_NATIVE_QT_LOCAL)
    m_state->socket.setReadBufferSize(static_cast<qint64>(BackendFrames::maximum_body + 4));
    QObject::connect(&m_state->socket, &QLocalSocket::connected, &m_state->socket, [weak] {
        auto state = weak.lock();
        if (!state || !state->owner) return;
        // A pipe name is not an identity. Check the kernel-provided peer and
        // same-user token before allowing a frame or notifying the view.
        if (!societyBackendPeerSameUser(&state->socket) || !state->verifier(std::nullopt)) {
            auto callback = state->owner->onError;
            state->socket.abort();
            if (callback) callback("The Society backend peer could not be verified.");
            return;
        }
        state->authenticated = true;
        auto callback = state->owner->onConnected;
        if (callback) callback();
    });
    QObject::connect(&m_state->socket, &QLocalSocket::readyRead, &m_state->socket, [weak] {
        auto state = weak.lock();
        if (!state || !state->owner || !state->authenticated) return;
        while (state->socket.bytesAvailable() > 0) {
            const auto bytes = state->socket.read(65536);
            if (bytes.isEmpty()) return;
            std::vector<ii::core::Value> messages;
            if (!state->frames.feed(std::string_view(bytes.constData(), std::size_t(bytes.size())), messages)) {
                auto error = state->frames.error(); auto callback = state->owner->onError;
                state->authenticated = false; state->socket.abort();
                if (callback) callback(std::move(error));
                return;
            }
            for (auto &message : messages) {
                if (!state->owner || !state->authenticated) return;
                auto callback = state->owner->onMessage;
                if (callback) callback(std::move(message));
            }
        }
    });
    QObject::connect(&m_state->socket, &QLocalSocket::disconnected, &m_state->socket, [weak] {
        auto state = weak.lock();
        if (!state || !state->owner || !state->authenticated) return;
        state->authenticated = false;
        auto callback = state->owner->onDisconnected;
        if (callback) callback();
    });
    QObject::connect(&m_state->socket, &QLocalSocket::errorOccurred, &m_state->socket,
        [weak](QLocalSocket::LocalSocketError error) {
            auto state = weak.lock();
            if (!state || !state->owner) return;
            const bool wasAuthenticated = state->authenticated;
            state->authenticated = false;
            if (wasAuthenticated) {
                auto disconnected = state->owner->onDisconnected;
                if (disconnected) disconnected();
            }
            if (!state->owner || error == QLocalSocket::PeerClosedError) return;
            auto callback = state->owner->onError;
            if (callback) callback(state->socket.errorString().toStdString());
        });
#else
    m_state->socket.connected = [weak] {
        auto state = weak.lock();
        if (!state || !state->owner) return;
        if (!state->verifier(state->socket.peer_credentials())) {
            auto callback = state->owner->onError;
            state->socket.close();
            if (callback) callback("The Society backend peer could not be verified.");
            return;
        }
        state->authenticated = true;
        auto callback = state->owner->onConnected;
        if (callback) callback();
    };
    m_state->socket.readable = [weak] {
        auto state = weak.lock();
        if (!state || !state->owner || !state->authenticated) return;
        while (state->socket.available_bytes()) {
            auto bytes = state->socket.read_some(std::min<std::size_t>(state->socket.available_bytes(), 65536));
            if (bytes.empty()) return;
            std::vector<ii::core::Value> messages;
            if (!state->frames.feed(bytes, messages)) {
                auto error = state->frames.error();
                auto callback = state->owner->onError;
                state->authenticated = false;
                state->socket.close();
                if (callback) callback(std::move(error));
                return;
            }
            for (auto &message : messages) {
                if (!state->owner || !state->authenticated) return;
                auto callback = state->owner->onMessage;
                if (callback) callback(std::move(message));
            }
        }
    };
    m_state->socket.disconnected = [weak] {
        auto state = weak.lock();
        if (!state || !state->owner) return;
        state->authenticated = false;
        auto callback = state->owner->onDisconnected;
        if (callback) callback();
    };
    m_state->socket.failed = [weak](std::string error) {
        auto state = weak.lock();
        if (!state || !state->owner) return;
        state->authenticated = false;
        auto callback = state->owner->onError;
        if (callback) callback(std::move(error));
    };
#endif
}

NativeBackendConnection::~NativeBackendConnection()
{
    m_state->owner = nullptr;
#if defined(SOCIETY_NATIVE_QT_LOCAL)
    m_state->socket.abort();
#else
    m_state->socket.close();
#endif
}

std::expected<void, std::string> NativeBackendConnection::connect(const std::string &path)
{
#if defined(SOCIETY_NATIVE_QT_LOCAL)
    if (!QCoreApplication::instance()) return std::unexpected("The Society local event loop is unavailable.");
    if (m_state->socket.state() != QLocalSocket::UnconnectedState)
        return std::unexpected("The Society backend connection is already active.");
    if (path.empty() || path.find('\0') != std::string::npos)
        return std::unexpected("The Society backend address is invalid.");
    m_state->frames.reset();
    m_state->socket.connectToServer(QString::fromUtf8(path.data(), qsizetype(path.size())));
    return {};
#elif defined(_WIN32)
    (void)path;
    return std::unexpected("The Society backend uses a Windows named pipe; its native adapter is not yet available.");
#else
    if (m_state->socket.state() != ii::network::SocketState::closed)
        return std::unexpected("The Society backend connection is already active.");
    m_state->frames.reset();
    ii::network::StreamOptions options;
    options.receive_bytes = BackendFrames::maximum_body + 4;
    options.pending_bytes = 2 * (BackendFrames::maximum_body + 4);
    auto result = m_state->socket.connect({path}, options);
    if (!result) return std::unexpected(result.error().message);
    return {};
#endif
}

bool NativeBackendConnection::send(const ii::core::Value &message)
{
    if (!m_state->authenticated) return false;
    auto frame = BackendFrames::encode(message);
#if defined(SOCIETY_NATIVE_QT_LOCAL)
    if (!frame || m_state->socket.bytesToWrite() + qint64(frame->size()) > qint64(2 * (BackendFrames::maximum_body + 4))) return false;
    if (m_state->socket.write(frame->data(), qint64(frame->size())) != qint64(frame->size())) {
        m_state->authenticated = false; m_state->socket.abort(); return false;
    }
    return true;
#else
    return frame && m_state->socket.write(*frame);
#endif
}

bool NativeBackendConnection::connected() const noexcept { return m_state->authenticated; }
void NativeBackendConnection::close()
{
    m_state->authenticated = false;
#if defined(SOCIETY_NATIVE_QT_LOCAL)
    m_state->socket.abort();
#else
    m_state->socket.close();
#endif
}
}
