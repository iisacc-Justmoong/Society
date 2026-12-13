#include "NativeBackendConnection.h"
#include <algorithm>
#include <utility>
#include <vector>

#if defined(SOCIETY_NATIVE_QT_LOCAL)
#include "Shared/LocalBackendPeer.h"
#include <QCoreApplication>
#include <QLocalSocket>
#elif defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <iiSDKCore/IO/NativePipe.h>
#include <array>
#include <chrono>
#include <deque>
#include <span>
#else
#include <unistd.h>
#endif

namespace society::native {
#if defined(_WIN32) && !defined(SOCIETY_NATIVE_QT_LOCAL)
namespace {
struct Handle final {
    HANDLE value = nullptr;
    ~Handle() { if (value && value != INVALID_HANDLE_VALUE) CloseHandle(value); }
    HANDLE release() { return std::exchange(value, nullptr); }
};

// A pipe name is local to this machine; a path supplied by a caller cannot
// redirect the connection to a remote host or another device namespace.
std::optional<std::wstring> localPipePath(const std::string &name) {
    if (name.empty() || name.size() > 240) return {};
    for (const unsigned char c : name)
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.')) return {};
    return L"\\\\.\\pipe\\" + std::wstring(name.begin(), name.end());
}

std::vector<std::byte> tokenUser(HANDLE token) {
    DWORD size = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, &size);
    if (!size) return {};
    std::vector<std::byte> bytes(size);
    if (!GetTokenInformation(token, TokenUser, bytes.data(), size, &size)) return {};
    return bytes;
}

// The pipe supplies the server PID. Its process token, not a claimed message
// field or pipe name, establishes the same-user boundary used by the daemon.
std::optional<DWORD> sameUserServer(HANDLE pipe) {
    ULONG pid = 0;
    if (!GetNamedPipeServerProcessId(pipe, &pid) || !pid) return {};
    Handle process{OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)}, own, peer;
    if (!process.value || !OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &own.value) ||
        !OpenProcessToken(process.value, TOKEN_QUERY, &peer.value)) return {};
    const auto a = tokenUser(own.value), b = tokenUser(peer.value);
    if (a.empty() || b.empty()) return {};
    const auto *ownUser = reinterpret_cast<const TOKEN_USER *>(a.data());
    const auto *peerUser = reinterpret_cast<const TOKEN_USER *>(b.data());
    if (!EqualSid(ownUser->User.Sid, peerUser->User.Sid)) return {};
    return static_cast<DWORD>(pid);
}
}
#endif

struct NativeBackendConnection::State {
    State(ii::runtime::EventLoop &loop, NativeBackendConnection *owner, PeerVerifier verifier)
#if defined(SOCIETY_NATIVE_QT_LOCAL)
        : owner(owner), verifier(std::move(verifier)) { (void)loop; }
    QLocalSocket socket;
#else
        : socket(loop), owner(owner), verifier(std::move(verifier))
#if defined(_WIN32)
        , sender(loop.sender())
#endif
        {}
    ii::network::LocalSocket socket;
#endif
    NativeBackendConnection *owner;
    PeerVerifier verifier;
    BackendFrames frames;
    bool authenticated = false;
    ConnectFailure lastFailure = ConnectFailure::none;
#if defined(_WIN32) && !defined(SOCIETY_NATIVE_QT_LOCAL)
    ii::runtime::EventLoop::Sender sender;
    std::optional<ii::io::Channel> pipe;
    std::optional<ii::runtime::TaskToken> timer;
    std::deque<std::string> output;
    std::size_t outputOffset = 0, pendingBytes = 0;
    std::uint64_t generation = 0;
    bool connecting = false;

    void stopPipe() {
        ++generation;
        authenticated = false;
        connecting = false;
        if (timer) (void)timer->cancel();
        timer.reset();
        if (pipe) (void)pipe->close();
        pipe.reset();
        output.clear();
        outputOffset = pendingBytes = 0;
    }

    void endPipe(std::string error) {
        auto *current = owner;
        auto onError = current ? current->onError : std::function<void(std::string)>{};
        auto onDisconnected = current ? current->onDisconnected : std::function<void()>{};
        stopPipe();
        const auto stoppedGeneration = generation;
        if (owner == current && owner && onDisconnected) onDisconnected();
        if (owner == current && owner && generation == stoppedGeneration && !error.empty() && onError)
            onError(std::move(error));
    }

    void pumpPipe() {
        if (!owner || !authenticated || !pipe) return;
        constexpr std::size_t chunk = 64 * 1024;
        for (int i = 0; i < 8 && !output.empty(); ++i) {
            const auto &front = output.front();
            const auto count = std::min(chunk, front.size() - outputOffset);
            const auto bytes = std::as_bytes(std::span(front.data() + outputOffset, count));
            const auto result = pipe->write(bytes);
            if (!result) {
                if (result.error().code == ii::io::ErrorCode::would_block || result.error().code == ii::io::ErrorCode::busy) break;
                endPipe("The Society backend pipe could not accept a request."); return;
            }
            if (!*result) break;
            outputOffset += *result;
            pendingBytes -= *result;
            if (outputOffset == front.size()) { output.pop_front(); outputOffset = 0; }
        }
        std::array<std::byte, chunk> buffer{};
        for (int i = 0; i < 8 && owner && authenticated && pipe; ++i) {
            const auto result = pipe->read(buffer);
            if (!result) {
                if (result.error().code == ii::io::ErrorCode::would_block || result.error().code == ii::io::ErrorCode::busy) break;
                endPipe("The Society backend pipe could not be read."); return;
            }
            if (result->eof) { endPipe({}); return; }
            if (!result->bytes) break;
            std::vector<ii::core::Value> messages;
            const std::string_view bytes(reinterpret_cast<const char *>(buffer.data()), result->bytes);
            if (!frames.feed(bytes, messages)) { endPipe(frames.error()); return; }
            for (auto &message : messages) {
                if (!owner || !authenticated) return;
                auto callback = owner->onMessage;
                if (callback) callback(std::move(message));
            }
        }
    }
#endif
};

NativeBackendConnection::NativeBackendConnection(ii::runtime::EventLoop &loop, PeerVerifier verifier)
    : m_state(std::make_shared<State>(loop, this, std::move(verifier)))
{
#if defined(SOCIETY_NATIVE_QT_LOCAL) || !defined(_WIN32)
    if (!m_state->verifier) {
        m_state->verifier = [](const auto &credentials) {
#if defined(SOCIETY_NATIVE_QT_LOCAL)
            // The OS peer check is mandatory before the optional verifier.
            (void)credentials;
            return true;
#else
            return credentials && credentials->user && *credentials->user == static_cast<std::uint64_t>(geteuid());
#endif
        };
    }
#endif
    std::weak_ptr<State> weak = m_state;
#if defined(SOCIETY_NATIVE_QT_LOCAL)
    m_state->socket.setReadBufferSize(static_cast<qint64>(BackendFrames::maximum_body + 4));
    QObject::connect(&m_state->socket, &QLocalSocket::connected, &m_state->socket, [weak] {
        auto state = weak.lock();
        if (!state || !state->owner) return;
        // A pipe name is not an identity. Check the kernel-provided peer and
        // same-user token before allowing a frame or notifying the view.
        if (!societyBackendPeerSameUser(&state->socket) || !state->verifier(std::nullopt)) {
            state->lastFailure = ConnectFailure::rejected;
            auto callback = state->owner->onError;
            state->socket.abort();
            if (callback) callback("The Society backend peer could not be verified.");
            return;
        }
        state->authenticated = true;
        state->lastFailure = ConnectFailure::none;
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
            if (error == QLocalSocket::ServerNotFoundError) state->lastFailure = ConnectFailure::unavailable;
            else if (error == QLocalSocket::ConnectionRefusedError) state->lastFailure = ConnectFailure::busy;
            else if (error == QLocalSocket::SocketAccessError) state->lastFailure = ConnectFailure::rejected;
            else state->lastFailure = ConnectFailure::internal;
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
        if (!state->verifier || !state->verifier(state->socket.peer_credentials())) {
            state->lastFailure = ConnectFailure::rejected;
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
    close();
}

std::expected<void, std::string> NativeBackendConnection::connect(const std::string &path)
{
    m_state->lastFailure = ConnectFailure::none;
#if defined(SOCIETY_NATIVE_QT_LOCAL)
    if (!QCoreApplication::instance()) {
        m_state->lastFailure = ConnectFailure::internal;
        return std::unexpected("The Society local event loop is unavailable.");
    }
    if (m_state->socket.state() != QLocalSocket::UnconnectedState) {
        m_state->lastFailure = ConnectFailure::internal;
        return std::unexpected("The Society backend connection is already active.");
    }
    if (path.empty() || path.find('\0') != std::string::npos) {
        m_state->lastFailure = ConnectFailure::invalid;
        return std::unexpected("The Society backend address is invalid.");
    }
#if defined(_WIN32)
    if (path.size() > 240 || std::any_of(path.begin(), path.end(), [](unsigned char c) {
            return !((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                     (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.');
        })) {
        m_state->lastFailure = ConnectFailure::invalid;
        return std::unexpected("The Society backend pipe name is invalid.");
    }
#endif
    m_state->frames.reset();
    m_state->socket.connectToServer(QString::fromUtf8(path.data(), qsizetype(path.size())));
    return {};
#elif defined(_WIN32)
    if (m_state->connecting || m_state->pipe) {
        m_state->lastFailure = ConnectFailure::internal;
        return std::unexpected("The Society backend connection is already active.");
    }
    const auto name = localPipePath(path);
    if (!name) {
        m_state->lastFailure = ConnectFailure::invalid;
        return std::unexpected("The Society backend pipe name is invalid.");
    }
    Handle handle{CreateFileW(name->c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                              SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr)};
    if (handle.value == INVALID_HANDLE_VALUE) {
        const auto error = GetLastError();
        m_state->lastFailure = error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND
            ? ConnectFailure::unavailable : error == ERROR_PIPE_BUSY ? ConnectFailure::busy
            : error == ERROR_ACCESS_DENIED ? ConnectFailure::rejected : ConnectFailure::internal;
        return std::unexpected("The Society backend pipe is unavailable.");
    }
    const auto process = sameUserServer(handle.value);
    if (!process) {
        m_state->lastFailure = ConnectFailure::rejected;
        return std::unexpected("The Society backend peer could not be verified.");
    }
    const ii::network::PeerCredentials credentials{.process = *process};
    if (m_state->verifier && !m_state->verifier(credentials)) {
        m_state->lastFailure = ConnectFailure::rejected;
        return std::unexpected("The Society backend peer could not be verified.");
    }
    auto channel = ii::io::NativePipe::adopt(reinterpret_cast<std::intptr_t>(handle.release()), ii::io::Access::read_write);
    if (!channel) {
        m_state->lastFailure = ConnectFailure::internal;
        return std::unexpected("The Society backend pipe could not be configured.");
    }
    m_state->frames.reset();
    m_state->pipe = std::move(*channel);
    m_state->connecting = true;
    const auto generation = ++m_state->generation;
    const std::weak_ptr<State> weak = m_state;
    const auto tick = m_state->sender.every(std::chrono::milliseconds(20), [weak, generation] {
        if (auto state = weak.lock(); state && state->generation == generation) state->pumpPipe();
    });
    if (!tick) { m_state->stopPipe(); m_state->lastFailure = ConnectFailure::internal; return std::unexpected("The Society backend event loop is unavailable."); }
    m_state->timer = tick.token;
    const auto connected = m_state->sender.post([weak, generation] {
        const auto state = weak.lock();
        if (!state || !state->owner || state->generation != generation || !state->pipe) return;
        state->connecting = false;
        state->authenticated = true;
        auto callback = state->owner->onConnected;
        if (callback) callback();
    });
    if (!connected) { m_state->stopPipe(); m_state->lastFailure = ConnectFailure::internal; return std::unexpected("The Society backend event loop is unavailable."); }
    return {};
#else
    if (m_state->socket.state() != ii::network::SocketState::closed) {
        m_state->lastFailure = ConnectFailure::internal;
        return std::unexpected("The Society backend connection is already active.");
    }
    m_state->frames.reset();
    ii::network::StreamOptions options;
    options.receive_bytes = BackendFrames::maximum_body + 4;
    options.pending_bytes = 2 * (BackendFrames::maximum_body + 4);
    auto result = m_state->socket.connect({path}, options);
    if (!result) { m_state->lastFailure = ConnectFailure::internal; return std::unexpected(result.error().message); }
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
#elif defined(_WIN32)
    constexpr auto maximumPending = 2 * (BackendFrames::maximum_body + 4);
    if (!frame || !m_state->pipe || frame->size() > maximumPending - m_state->pendingBytes) return false;
    const auto size = frame->size();
    m_state->output.push_back(std::move(*frame));
    m_state->pendingBytes += size;
    return true;
#else
    return frame && m_state->socket.write(*frame);
#endif
}

bool NativeBackendConnection::connected() const noexcept { return m_state->authenticated; }
NativeBackendConnection::ConnectFailure NativeBackendConnection::lastFailure() const noexcept { return m_state->lastFailure; }
void NativeBackendConnection::close()
{
#if defined(_WIN32) && !defined(SOCIETY_NATIVE_QT_LOCAL)
    m_state->stopPipe();
#endif
    m_state->authenticated = false;
#if defined(SOCIETY_NATIVE_QT_LOCAL)
    m_state->socket.abort();
#else
    m_state->socket.close();
#endif
}
}
