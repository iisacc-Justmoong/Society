#include "NativeFilesSession.h"
#include <algorithm>
#include <utility>

namespace society::native {
NativeFilesSession::NativeFilesSession(ii::runtime::EventLoop &loop, NativeFilesViewModel &model,
                                       std::string address, int retryIntervalMs)
    : connection(loop), binding(connection, model), address(std::move(address)) {
    retry.setInterval(std::max(1, retryIntervalMs));
}

namespace {
// Reporting and retry order are controlled here rather than by the data owner.
// The supplied session outlives callbacks attached to its own timer and socket.
void report(NativeFilesSession &session, std::string error) {
    if (error.empty()) error = "Society backend error";
    if (session.lastError == error) return;
    session.lastError = error;
    if (session.presentError) session.presentError(std::move(error));
}

// Only an absent local service authorizes a bounded startup request. A denied
// peer never does. Retries stay on the owning thread and cannot flood launches.
void reportOrStart(NativeFilesSession &session, std::string error) {
    if (session.connection.lastFailure() == NativeBackendConnection::ConnectFailure::unavailable && session.startBackend) {
        const auto now = std::chrono::steady_clock::now();
        if (!session.lastStart || now - *session.lastStart >= std::chrono::seconds(3)) {
            session.lastStart = now;
            if (!session.startBackend()) report(session, std::move(error));
        }
        return;
    }
    report(session, std::move(error));
}

void attempt(NativeFilesSession &session) {
    if (session.pending || session.connection.connected()) return;
    // iiNetwork retains a failed socket state until explicitly closed. The
    // previous operation is finished here, so reset that state before retrying.
    session.connection.close();
    session.pending = true;
    if (auto result = session.connection.connect(session.address); !result) {
        session.pending = false;
        reportOrStart(session, result.error());
    }
}
}

void connectNativeFilesSession(NativeFilesSession &session) {
    if (!session.initialized) {
        session.initialized = true;
        session.presentError = std::move(session.connection.onError);
        const auto disconnected = std::move(session.connection.onDisconnected);
        auto *state = &session;
        session.connection.onDisconnected = [state, disconnected] {
            state->pending = false;
            if (disconnected) disconnected();
        };
        session.connection.onConnected = [state] { state->pending = false; state->lastError.clear(); };
        session.connection.onError = [state](std::string error) { state->pending = false; reportOrStart(*state, std::move(error)); };
        QObject::connect(&session.retry, &QTimer::timeout, &session.retry, [state] { attempt(*state); });
    }
    if (session.address.empty()) { report(session, "Cannot locate the Society backend"); return; }
    if (!session.retry.isActive()) session.retry.start();
    attempt(session);
}
}
