#include "ClientReplication.h"
#include "NetworkDriveController.h"
#include "Society/Account/AccountController.h"
#include <QDir>
#include <QThread>

bool bindClientReplication(NetworkDriveController &network, AccountController &account,
                           const QString &container)
{
    // A mobile process may join the account's host, but must never promote
    // itself to a host or silently choose a different local container.
    if (network.hostModeAvailable() || container.isEmpty() || !QDir::isAbsolutePath(container)
        || network.thread() != account.thread() || network.thread() != QThread::currentThread())
        return false;
    network.setContainerPath(container);
    network.setAccountSession(&account);
    return true;
}
