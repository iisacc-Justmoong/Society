#pragma once

#include "NativeBackendWire.h"
#include "NativeFilesViewModel.h"
#include <QLocalSocket>
#include <QTimer>
#include <functional>
#include <memory>
#include <string>

namespace society::native {

/// One view-owned connection to an in-process backend. Both this object and
/// the model belong to the UI thread. The supplied dispatch function consumes
/// its descriptor on every path and transfers it to the backend's thread.
/// Destroying the session closes its endpoint and removes model callbacks.
struct NativeEmbeddedFilesSession final {
    using Dispatch = std::function<bool(int)>;
    NativeEmbeddedFilesSession(NativeFilesViewModel &model, Dispatch dispatch, int retryIntervalMs = 1000);
    ~NativeEmbeddedFilesSession();
    NativeEmbeddedFilesSession(const NativeEmbeddedFilesSession &) = delete;
    NativeEmbeddedFilesSession &operator=(const NativeEmbeddedFilesSession &) = delete;

    NativeFilesViewModel &model;
    Dispatch dispatch;
    std::unique_ptr<QLocalSocket> socket;
    BackendFrames frames;
    std::string lastError;
    bool initialized=false;
    QTimer retry;
};

/// Create an unnamed local stream and verify its kernel-provided same-process
/// peer before any request. The bounded backend framing is shared with the
/// desktop client. The timer retries only while the owning view remains alive.
void connectNativeEmbeddedFilesSession(NativeEmbeddedFilesSession &session);

}
