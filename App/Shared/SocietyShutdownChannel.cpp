#include "SocietyShutdownChannel.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocalServer>
#include <QLocalSocket>
#include <QTimer>

#include <memory>
#include <utility>
#if defined(Q_OS_UNIX)
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>
#endif

namespace society::uninstall {
namespace {
constexpr auto request = "society-uninstall-shutdown-v1\n";

QString channelName(const QString &root, quint64 pid) {
    if (pid <= 1 || !QDir::isAbsolutePath(root) || QDir::cleanPath(root) != root) return {};
    const auto identity = QCryptographicHash::hash(root.toUtf8() + ':' + QByteArray::number(pid),
                                                   QCryptographicHash::Sha256).toHex().left(32);
    const auto name = QStringLiteral("society-shutdown-") + QString::fromLatin1(identity);
#ifdef Q_OS_WIN
    return name;
#else
    // A fixed short socket name avoids the small sockaddr_un path limit and is
    // independent of a launch agent's TMPDIR. UserAccessOption restricts peers.
    return QDir(QStringLiteral("/tmp")).filePath(name);
#endif
}

#if defined(Q_OS_UNIX)
// Qt may replace an existing Unix socket during listen. Check the existing
// entry first: only an unresponsive socket owned by this user can be removed.
// In particular an active endpoint and any regular file are never replaced.
bool prepareSocketPath(const QString &name, QString &error) {
    const auto encoded = QFile::encodeName(name);
    struct stat before{};
    if (::lstat(encoded.constData(), &before) != 0) {
        if (errno == ENOENT) return true;
        error = QStringLiteral("The shutdown socket path cannot be inspected."); return false;
    }
    if (!S_ISSOCK(before.st_mode) || before.st_uid != ::geteuid()) {
        error = QStringLiteral("The shutdown socket path belongs to another item."); return false;
    }
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    if (static_cast<std::size_t>(encoded.size()) >= sizeof(address.sun_path)) {
        error = QStringLiteral("The shutdown socket path is too long."); return false;
    }
    std::memcpy(address.sun_path, encoded.constData(), static_cast<std::size_t>(encoded.size()) + 1);
    const int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) { error = QStringLiteral("The shutdown socket cannot be checked."); return false; }
    const int flags = ::fcntl(fd, F_GETFL);
    if (flags < 0 || ::fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) {
        ::close(fd); error = QStringLiteral("The shutdown socket cannot be checked."); return false;
    }
    const int connected = ::connect(fd, reinterpret_cast<sockaddr *>(&address), sizeof(address));
    const int failure = errno;
    ::close(fd);
    if (connected == 0 || failure != ECONNREFUSED) {
        error = QStringLiteral("The shutdown socket is already in use or cannot be checked."); return false;
    }
    struct stat current{};
    if (::lstat(encoded.constData(), &current) != 0 || current.st_dev != before.st_dev ||
        current.st_ino != before.st_ino || !S_ISSOCK(current.st_mode) || current.st_uid != before.st_uid ||
        ::unlink(encoded.constData()) != 0) {
        error = QStringLiteral("The stale shutdown socket could not be removed safely."); return false;
    }
    return true;
}
#endif
}

ShutdownChannelResult installSocietyShutdownChannel(QObject *parent, const QString &root,
                                                      quint64 pid, std::function<void()> onShutdown) {
    const auto name = channelName(root, pid);
    const QFileInfo directory(root);
    if (!parent || !onShutdown || name.isEmpty() || !directory.isDir() || directory.isSymLink() || directory.isJunction())
        return {false, QStringLiteral("The shutdown channel has an invalid lifecycle directory.")};
#if defined(Q_OS_UNIX)
    QString pathError;
    if (!prepareSocketPath(name, pathError)) return {false, pathError};
#endif
    auto *server = new QLocalServer(parent);
    server->setSocketOptions(QLocalServer::UserAccessOption);
    if (!server->listen(name)) {
        const auto error = server->errorString();
        delete server;
        return {false, error};
    }
    QObject::connect(server, &QLocalServer::newConnection, server, [server, onShutdown = std::move(onShutdown)] {
        while (auto *socket = server->nextPendingConnection()) {
            socket->setParent(server);
            socket->setReadBufferSize(128);
            auto bytes = std::make_shared<QByteArray>();
            QObject::connect(socket, &QLocalSocket::readyRead, socket, [socket, bytes, onShutdown] {
                *bytes += socket->readAll();
                if (bytes->size() > 128) { socket->disconnectFromServer(); return; }
                if (!bytes->contains('\n')) return;
                const bool accepted = *bytes == QByteArray(request);
                socket->disconnectFromServer();
                if (accepted) onShutdown();
            });
            QObject::connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
            QTimer::singleShot(3000, socket, &QObject::deleteLater);
        }
    });
    return {true, {}};
}

ShutdownChannelResult requestSocietyShutdown(const QString &root, quint64 pid) {
    const auto name = channelName(root, pid);
    if (name.isEmpty()) return {false, QStringLiteral("The shutdown target is invalid.")};
    QLocalSocket socket;
    socket.connectToServer(name, QIODevice::WriteOnly);
    if (!socket.waitForConnected(1500)) return {false, socket.errorString()};
    const QByteArray bytes(request);
    if (socket.write(bytes) != bytes.size() || !socket.waitForBytesWritten(1500))
        return {false, socket.errorString()};
    socket.disconnectFromServer();
    return {true, {}};
}

} // namespace society::uninstall
