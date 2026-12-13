#pragma once

#include <QObject>
#include <QString>
#include <functional>

namespace iisacc::accounts { class AccountManager; }

// Registers only a verified, currently selected desktop container after the
// account service has confirmed that no host exists. The service's revision
// precondition arbitrates simultaneous first registrations on two machines.
// The caller owns the manager and the selection callback for this lifetime;
// both are used on the manager's event-loop thread.
class AccountDriveRegistration final : public QObject {
public:
    // Returns the currently selected local container, or an empty string if
    // selection has ended. The callback must not perform network operations.
    using SelectedContainer = std::function<QString()>;
    // The manager must outlive this object. A failed registration leaves the
    // local container untouched and can be retried after a later successful read.
    AccountDriveRegistration(iisacc::accounts::AccountManager *manager,
                             SelectedContainer selected, QObject *parent = nullptr);

private:
    iisacc::accounts::AccountManager *manager_;
    SelectedContainer selected_;
    bool pending_ = false;
};
