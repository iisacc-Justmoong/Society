#include "NativeEmbeddedFilesSession.h"
#include "Shared/ConnectedLocalSocket.h"
#include "Shared/LocalBackendPeer.h"
#include <QCoreApplication>
#include <algorithm>
#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>
#include <utility>
#include <vector>

namespace society::native {
NativeEmbeddedFilesSession::NativeEmbeddedFilesSession(NativeFilesViewModel &view, Dispatch send, int interval)
    : model(view), dispatch(std::move(send))
{
    retry.setInterval(std::max(1,interval));
}

NativeEmbeddedFilesSession::~NativeEmbeddedFilesSession()
{
    retry.stop();
    model.onRequest={};
    model.onReconnect={};
    if (socket) {
        QObject::disconnect(socket.get(),nullptr,&retry,nullptr);
        socket->abort();
    }
}

namespace {
void report(NativeEmbeddedFilesSession &session, std::string error)
{
    if (session.lastError==error) return;
    session.lastError=error;
    session.model.backendError(std::move(error));
}

void attempt(NativeEmbeddedFilesSession &session)
{
    if (session.socket && session.socket->state()==QLocalSocket::ConnectedState) return;
    session.socket.reset();
    session.frames.reset();
    int pair[2]{-1,-1};
    if (::socketpair(AF_UNIX,SOCK_STREAM,0,pair)!=0) {
        report(session,"The Society backend connection is unavailable."); return;
    }
    if (::fcntl(pair[0],F_SETFD,FD_CLOEXEC)<0 || ::fcntl(pair[1],F_SETFD,FD_CLOEXEC)<0) {
        ::close(pair[0]); ::close(pair[1]);
        report(session,"The Society backend connection is unavailable."); return;
    }
    auto local=society::local::adoptConnectedSocket(pair[0]);
    if (!local || !societyBackendPeerSameUser(local.get())
        || societyBackendPeerPid(local.get())!=QCoreApplication::applicationPid()) {
        ::close(pair[1]);
        report(session,"The Society backend peer could not be verified."); return;
    }
    local->setReadBufferSize(qint64(BackendFrames::maximum_body+4));
    auto *state=&session;
    auto *endpoint=local.get();
    QObject::connect(endpoint,&QLocalSocket::readyRead,&session.retry,[state,endpoint] {
        if (state->socket.get()!=endpoint) return;
        while (endpoint->bytesAvailable()>0) {
            const auto bytes=endpoint->read(65536);
            if (bytes.isEmpty()) return;
            std::vector<ii::core::Value> messages;
            if (!state->frames.feed(std::string_view(bytes.constData(),std::size_t(bytes.size())),messages)) {
                const auto error=state->frames.error();
                endpoint->abort(); report(*state,error); return;
            }
            for (auto &message:messages) {
                if (state->socket.get()!=endpoint || endpoint->state()!=QLocalSocket::ConnectedState) return;
                state->model.receive(message);
            }
        }
    });
    QObject::connect(endpoint,&QLocalSocket::disconnected,&session.retry,[state,endpoint] {
        if (state->socket.get()==endpoint) state->model.disconnected();
    });
    session.socket=std::move(local);
    if (!session.dispatch || !session.dispatch(pair[1])) {
        if (!session.dispatch) ::close(pair[1]);
        endpoint->abort();
        report(session,"The Society backend is unavailable."); return;
    }
    session.lastError.clear();
}
}

void connectNativeEmbeddedFilesSession(NativeEmbeddedFilesSession &session)
{
    if (!session.initialized) {
        session.initialized=true;
        auto *state=&session;
        session.model.onRequest=[state](ii::core::Value message) {
            if (!state->socket || state->socket->state()!=QLocalSocket::ConnectedState) return false;
            const auto frame=BackendFrames::encode(message);
            if (!frame || state->socket->bytesToWrite()+qint64(frame->size())>qint64(2*(BackendFrames::maximum_body+4))) return false;
            if (state->socket->write(frame->data(),qint64(frame->size()))!=qint64(frame->size())) {
                state->socket->abort(); return false;
            }
            return true;
        };
        QObject::connect(&session.retry,&QTimer::timeout,&session.retry,[state] { attempt(*state); });
    }
    if (!session.retry.isActive()) session.retry.start();
    attempt(session);
}
}
