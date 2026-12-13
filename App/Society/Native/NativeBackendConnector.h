#pragma once
#include "NativeBackendConnection.h"
#include <functional>
#include <memory>
#include <string>

namespace society::native {
// Owns one explicit connection attempt and its bounded startup retries. The
// connection, callbacks and coordinator all belong to the same Core loop.
class NativeBackendConnector final {
public:
    using Launch = std::function<bool()>;
    NativeBackendConnector(ii::runtime::EventLoop &, NativeBackendConnection &, Launch);
    ~NativeBackendConnector();
    NativeBackendConnector(const NativeBackendConnector &) = delete;
    NativeBackendConnector &operator=(const NativeBackendConnector &) = delete;
    void reconnect(std::string address);
    void cancel();
    std::function<void(std::string)> onError;
private:
    struct State;
    std::shared_ptr<State> m_state;
};
}
