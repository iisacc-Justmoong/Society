#pragma once

#include "NativeFilesClient.h"
#include <QTimer>
#include <chrono>
#include <functional>
#include <optional>
#include <string>

namespace society::native {

/// Owns the data and resources for one Storage view's daemon connection.
/// The view model and event loop must outlive this session on their owner thread;
/// the timer is destroyed before the binding and cannot outlive either one.
struct NativeFilesSession final {
    NativeFilesSession(ii::runtime::EventLoop &loop, NativeFilesViewModel &model,
                       std::string address, int retryIntervalMs = 1000);
    NativeFilesSession(const NativeFilesSession &) = delete;
    NativeFilesSession &operator=(const NativeFilesSession &) = delete;

    NativeBackendConnection connection;
    NativeFilesClient binding;
    std::string address, lastError;
    std::function<void(std::string)> presentError;
    // The host supplies any daemon launcher; the session never discovers or
    // starts an executable through an implicit global dependency.
    std::function<bool()> startBackend;
    std::optional<std::chrono::steady_clock::time_point> lastStart;
    bool pending = false, initialized = false;
    QTimer retry;
};

/// Start or resume this session on its owner thread. The existing transport
/// verifies the local peer; one pending attempt is allowed and identical
/// failures are reported once until the connection succeeds or the error changes.
void connectNativeFilesSession(NativeFilesSession &session);
}
