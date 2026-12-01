#pragma once

#include <QString>
#include <QtGlobal>
#include <functional>

class QObject;

namespace society::uninstall {

struct ShutdownChannelResult final {
    bool ok = false;
    QString error;
};

/// Install a same-user, per-process local channel under the supplied lifecycle
/// identity. The parent owns the server; the callback runs on its thread only
/// after a complete, bounded shutdown request has been received.
[[nodiscard]] ShutdownChannelResult installSocietyShutdownChannel(QObject *parent, const QString &lifecycleRoot,
    quint64 pid, std::function<void()> onShutdown);

/// Send a bounded shutdown request to a known process. Successful delivery is
/// not proof of process exit; the caller must wait and acquire the gate.
[[nodiscard]] ShutdownChannelResult requestSocietyShutdown(const QString &lifecycleRoot, quint64 pid);

} // namespace society::uninstall
