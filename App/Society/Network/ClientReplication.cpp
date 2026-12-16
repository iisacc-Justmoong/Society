#include "ClientReplication.h"
#include "NetworkDriveController.h"
#include "Society/Account/AccountController.h"
#include <QDir>
#include <QPointer>
#include <QThread>

bool bindClientReplication(NetworkDriveController &network, AccountController &account,
                           const QString &container)
{
    // A mobile process may join the account's host, but must never promote
    // itself to a host or silently choose a different local container.
    if (network.hostModeAvailable() || container.isEmpty() || !QDir::isAbsolutePath(container)
        || network.thread() != account.thread() || network.thread() != QThread::currentThread())
        return false;
    const QString selected = container;
    const QPointer<NetworkDriveController> alive(&network);
    const QPointer<AccountController> requested(&account);
    network.setContainerPath(selected);
    if (!alive || !requested || alive->containerPath() != selected) return false;
    alive->setAccountSession(requested.data());
    return alive && requested && alive->containerPath() == selected && alive->accountSession() == requested.data();
}
