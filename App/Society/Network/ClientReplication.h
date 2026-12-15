#pragma once

#include <QString>

class AccountController;
class NetworkDriveController;

/// Bind an already selected local container and account to a client-only
/// network controller. The caller owns all three inputs and must invoke this
/// on their common thread. Failure leaves the controller unchanged; account
/// credentials and transport configuration remain under the account's control.
bool bindClientReplication(NetworkDriveController &network, AccountController &account,
                           const QString &container);
