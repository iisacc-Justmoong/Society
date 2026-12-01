#include "Shared/SocietyShutdownChannel.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QLocalSocket>
#include <QTimer>

#include <chrono>
#include <iostream>
#include <stdexcept>
#if defined(Q_OS_UNIX)
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <cstring>
#endif

using namespace society::uninstall;

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    try {
        const auto directory = QString::fromUtf8(SOCIETY_TEST_DIRECTORY) + "/shutdown-" +
            QString::number(std::chrono::steady_clock::now().time_since_epoch().count());
        if (!QDir().mkpath(directory)) throw std::runtime_error("Cannot prepare shutdown fixture");
#if defined(Q_OS_UNIX)
        const auto identity = QCryptographicHash::hash(directory.toUtf8() + ":412345",
            QCryptographicHash::Sha256).toHex().left(32);
        const auto socketPath = QFile::encodeName(QStringLiteral("/tmp/society-shutdown-") + QString::fromLatin1(identity));
        sockaddr_un address{};
        address.sun_family = AF_UNIX;
        if (static_cast<std::size_t>(socketPath.size()) >= sizeof(address.sun_path))
            throw std::runtime_error("Shutdown fixture socket path is too long");
        std::memcpy(address.sun_path, socketPath.constData(), static_cast<std::size_t>(socketPath.size()) + 1);
        const auto stale = ::socket(AF_UNIX, SOCK_STREAM, 0);
        if (stale < 0 || ::bind(stale, reinterpret_cast<sockaddr *>(&address), sizeof(address)) != 0)
            throw std::runtime_error("Cannot prepare stale shutdown socket");
        ::close(stale);
        const auto collisionIdentity = QCryptographicHash::hash(directory.toUtf8() + ":412347",
            QCryptographicHash::Sha256).toHex().left(32);
        const auto collisionPath = QStringLiteral("/tmp/society-shutdown-") + QString::fromLatin1(collisionIdentity);
        QFile collision(collisionPath);
        if (!collision.open(QIODevice::WriteOnly) || collision.write("keep") != 4)
            throw std::runtime_error("Cannot prepare socket collision fixture");
        collision.close();
        QObject collisionParent;
        if (installSocietyShutdownChannel(&collisionParent, directory, 412347, [] {}).ok || !collision.exists())
            throw std::runtime_error("A non-socket item was removed from the shutdown path");
        if (!collision.remove()) throw std::runtime_error("Cannot remove socket collision fixture");
#endif
        bool stopped = false;
        QEventLoop wait;
        const auto installed = installSocietyShutdownChannel(&app, directory, 412345, [&] { stopped = true; wait.quit(); });
        if (!installed.ok) throw std::runtime_error(installed.error.toStdString());
        QObject duplicate;
        if (installSocietyShutdownChannel(&duplicate, directory, 412345, [] {}).ok)
            throw std::runtime_error("An active shutdown channel was replaced");
        if (!requestSocietyShutdown(directory, 412345).ok) throw std::runtime_error("Cannot send shutdown request");
        QTimer::singleShot(3000, &wait, &QEventLoop::quit);
        wait.exec();
        if (!stopped) throw std::runtime_error("A same-user shutdown request was not delivered");
        if (requestSocietyShutdown(directory, 412346).ok) throw std::runtime_error("An absent process was reported as stopped");
        std::cout << "UNINSTALL_SHUTDOWN_CHANNEL_OK\n";
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
