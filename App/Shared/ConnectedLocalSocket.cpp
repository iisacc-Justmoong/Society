#include "ConnectedLocalSocket.h"

#include <QLocalSocket>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

namespace society::local {
namespace {
/// Owns one descriptor until its scope ends. It never shares ownership with Qt.
struct Descriptor final {
    int value = -1;
    ~Descriptor() { if (value >= 0) ::close(value); }
};
}

std::unique_ptr<QLocalSocket> adoptConnectedSocket(int descriptor)
{
    Descriptor original{descriptor};
    if (descriptor < 0) return {};
    struct stat identity{};
    sockaddr_storage local{}, peer{};
    socklen_t localSize=sizeof(local), peerSize=sizeof(peer), typeSize=sizeof(int);
    int type=0;
    if (::fstat(descriptor,&identity) || !S_ISSOCK(identity.st_mode)
        || ::getsockname(descriptor,reinterpret_cast<sockaddr *>(&local),&localSize)
        || ::getpeername(descriptor,reinterpret_cast<sockaddr *>(&peer),&peerSize)
        || local.ss_family!=AF_UNIX || peer.ss_family!=AF_UNIX
        || ::getsockopt(descriptor,SOL_SOCKET,SO_TYPE,&type,&typeSize) || type!=SOCK_STREAM)
        return {};
    const int copy=::fcntl(descriptor,F_DUPFD_CLOEXEC,0);
    if (copy<0) return {};
    auto socket=std::make_unique<QLocalSocket>();
    if (socket->setSocketDescriptor(copy,QLocalSocket::ConnectedState,QIODevice::ReadWrite)) return socket;
    // Qt can either retain or close the passed descriptor when initialization
    // fails. Destroy it first, then close only a still-open duplicate of the
    // original socket; never close an unrelated descriptor reused meanwhile.
    socket.reset();
    struct stat remaining{};
    if (!::fstat(copy,&remaining) && remaining.st_dev==identity.st_dev && remaining.st_ino==identity.st_ino
        && S_ISSOCK(remaining.st_mode)) ::close(copy);
    return {};
}
}
