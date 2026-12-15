// Compile the real peer-identity boundary with the iOS SDK. iOS has no
// independently distributed Society daemon, so desktop-only process APIs must
// not be required just to build a client. This fixture performs no I/O.
#include "../App/Shared/LocalBackendPeer.h"

#ifndef Q_OS_IOS
#error This fixture must be compiled for iOS.
#endif

// Keep every peer check reachable to the compiler without opening a socket.
void compileIosBackendPeerChecks(QLocalSocket *socket, const QString &path)
{
    (void)societyBackendPeerPid(socket);
    (void)societyBackendPeerSameUser(socket);
    (void)societyBackendPeerMatchesExecutable(socket, path);
}
