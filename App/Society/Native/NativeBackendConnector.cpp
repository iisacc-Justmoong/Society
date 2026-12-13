#include "NativeBackendConnector.h"
#include <chrono>
#include <optional>
#include <utility>

namespace society::native {
struct NativeBackendConnector::State final : std::enable_shared_from_this<State> {
    State(ii::runtime::EventLoop &loop, NativeBackendConnection &connection,
          NativeBackendConnector *owner, Launch launch)
        : sender(loop.sender()), connection(connection), owner(owner), launch(std::move(launch)) {}
    ii::runtime::EventLoop::Sender sender;
    NativeBackendConnection &connection;
    NativeBackendConnector *owner;
    Launch launch;
    std::optional<ii::runtime::TaskToken> retry;
    std::string address;
    std::uint64_t generation = 0;
    unsigned attempts = 0;
    bool startRequested = false;
    std::optional<std::chrono::steady_clock::time_point> lastLaunch;

    void cancel() {
        ++generation;
        if (retry) (void)retry->cancel();
        retry.reset();
        connection.close();
    }
    void fail(std::string message) {
        if (!owner) return;
        auto callback = owner->onError;
        if (callback) callback(std::move(message));
    }
    void attempt(std::uint64_t current) {
        if (!owner || generation != current) return;
        retry.reset();
        const auto result = connection.connect(address);
        if (result) return;
        const auto failure = connection.lastFailure();
        if (failure != NativeBackendConnection::ConnectFailure::unavailable &&
            failure != NativeBackendConnection::ConnectFailure::busy) {
            fail(result.error()); return;
        }
        if (failure == NativeBackendConnection::ConnectFailure::unavailable && !startRequested) {
            startRequested = true;
            const auto now = std::chrono::steady_clock::now();
            if (!lastLaunch || now - *lastLaunch >= std::chrono::seconds(3)) {
                if (!launch || !launch()) { fail(result.error()); return; }
                lastLaunch = now;
            }
        }
        if (++attempts >= 60) { fail("The Society background service did not become available."); return; }
        const std::weak_ptr<State> weak = weak_from_this();
        const auto scheduled = sender.after(std::chrono::milliseconds(250), [weak, current] {
            if (const auto state = weak.lock()) state->attempt(current);
        });
        if (!scheduled) { fail("The Society backend event loop is unavailable."); return; }
        retry = scheduled.token;
    }
};

NativeBackendConnector::NativeBackendConnector(ii::runtime::EventLoop &loop,
                                               NativeBackendConnection &connection, Launch launch)
    : m_state(std::make_shared<State>(loop, connection, this, std::move(launch))) {}
NativeBackendConnector::~NativeBackendConnector() { m_state->owner = nullptr; cancel(); }
void NativeBackendConnector::reconnect(std::string address) {
    const auto state = m_state;
    state->cancel();
    state->address = std::move(address);
    state->attempts = 0;
    state->startRequested = false;
    state->attempt(state->generation);
}
void NativeBackendConnector::cancel() { m_state->cancel(); }
}
