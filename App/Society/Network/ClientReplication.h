#pragma once

#include <QString>

class AccountController;
class NetworkDriveController;

/// Bind an already selected local container and account to a client-only
/// network controller. The caller owns all three inputs and must invoke this
/// on their common thread. Invalid inputs leave the controller unchanged. If a
/// direct observer supersedes the selection or account while binding, failure
/// preserves that observer's decision. Success means both requested bindings
/// still match on return; it does not imply authentication or connection.
/// Account credentials and transport configuration remain account-owned.
bool bindClientReplication(NetworkDriveController &network, AccountController &account,
                           const QString &container);
