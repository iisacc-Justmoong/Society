#pragma once

#include <iiAccountManager/AccountViewModel.h>
#include <QPointer>
#include <QObject>
#include <functional>
#include <string>

namespace iisacc::accounts { class AccountManager; }

/// A value-only request crossing from the native UI to the account thread.
/// Passwords and verification codes are used only for the requested operation;
/// callers must neither log nor persist this value.
struct AppsAccountCommand final {
    enum class Kind { show, navigate, login, requestSignup, completeSignup, verifyLogin,
                      resendLoginCode, refresh, logout, manageAccount, openTerms, changeSignupEmail };
    Kind kind = Kind::show;
    iisacc::accounts::presentation::Screen screen = iisacc::accounts::presentation::Screen::closed;
    iisacc::accounts::presentation::Registration registration;
    std::string first, second;
};

/// Construct the existing account model's action ports from an explicitly
/// supplied dispatcher. The dispatcher owns thread transfer and lifetime.
[[nodiscard]] iisacc::accounts::presentation::AccountActions appsAccountActions(
    std::function<bool(AppsAccountCommand)> dispatch);

/// Observe an account on its owning thread for the native app's license
/// inventory. Checks run after account transitions settle and also cover a
/// previously restored session. The supplied lifetime owns the connections;
/// the manager is borrowed and may be destroyed before that lifetime ends.
[[nodiscard]] bool observeAppsAccountLicenses(iisacc::accounts::AccountManager *manager, QObject *lifetime);

/// Adapts the existing account manager on its owning Qt thread. The manager is
/// borrowed and must outlive this adapter. Snapshots contain presentation data,
/// never passwords, cookies, session tokens or license proofs. The caller owns
/// cross-thread delivery and decides how to open a user-requested external URL.
class AppsAccountAdapter final : public QObject {
public:
    using Snapshot = iisacc::accounts::presentation::AccountViewState;
    using Publish = std::function<void(Snapshot)>;
    using OpenExternal = std::function<void(std::string)>;

    AppsAccountAdapter(iisacc::accounts::AccountManager *manager, Publish publish,
                       OpenExternal openExternal, QObject *parent = nullptr);

    /// Execute on the manager's thread. Returns whether the manager accepted
    /// the request; network completion and errors arrive in later snapshots.
    [[nodiscard]] bool execute(const AppsAccountCommand &command);

private:
    void scheduleSnapshot();
    void publishSnapshot();
    QPointer<iisacc::accounts::AccountManager> manager_;
    Publish publish_;
    OpenExternal openExternal_;
    bool scheduled_ = false;
};
