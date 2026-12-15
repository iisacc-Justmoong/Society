#include "AppsAccountAdapter.h"

#include <iiAccountManager>
#include <QMetaObject>
#include <QThread>
#include <QUrl>
#include <stdexcept>
#include <utility>

namespace {
namespace presentation = iisacc::accounts::presentation;
using Manager = iisacc::accounts::AccountManager;
using Kind = AppsAccountCommand::Kind;

QString text(std::string_view value) {
    return QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size()));
}
std::string utf8(const QString &value) {
    const auto bytes = value.toUtf8();
    return {bytes.constData(), static_cast<std::size_t>(bytes.size())};
}
QVariantMap registration(const presentation::Registration &value) {
    return {{"displayName", text(value.displayName)}, {"userId", text(value.userId)},
            {"email", text(value.email)}, {"password", text(value.password)},
            {"passwordConfirmation", text(value.confirmation)}, {"termsAccepted", value.termsAccepted},
            {"emailMarketingConsent", value.marketingConsent}};
}
}

presentation::AccountActions appsAccountActions(std::function<bool(AppsAccountCommand)> dispatch) {
    presentation::AccountActions actions;
    actions.navigate = [dispatch](presentation::Screen screen) { (void)dispatch({.kind = Kind::navigate, .screen = screen}); };
    actions.login = [dispatch](std::string_view email, std::string_view password) {
        return dispatch({.kind = Kind::login, .first = std::string(email), .second = std::string(password)});
    };
    actions.requestSignup = [dispatch](const presentation::Registration &value) {
        return dispatch({.kind = Kind::requestSignup, .registration = value});
    };
    actions.completeSignup = [dispatch](const presentation::Registration &value, std::string_view code) {
        return dispatch({.kind = Kind::completeSignup, .registration = value, .first = std::string(code)});
    };
    actions.verifyLogin = [dispatch](std::string_view code) { return dispatch({.kind = Kind::verifyLogin, .first = std::string(code)}); };
    actions.resendLoginCode = [dispatch] { return dispatch({.kind = Kind::resendLoginCode}); };
    actions.refresh = [dispatch] { return dispatch({.kind = Kind::refresh}); };
    actions.logout = [dispatch] { return dispatch({.kind = Kind::logout}); };
    actions.manageAccount = [dispatch] { (void)dispatch({.kind = Kind::manageAccount}); };
    actions.openTerms = [dispatch] { (void)dispatch({.kind = Kind::openTerms}); };
    actions.changeSignupEmail = [dispatch] { (void)dispatch({.kind = Kind::changeSignupEmail}); };
    return actions;
}

bool observeAppsAccountLicenses(Manager *manager, QObject *lifetime) {
    if (!manager || !lifetime || manager->thread() != QThread::currentThread()
        || lifetime->thread() != QThread::currentThread()) return false;
    const QPointer<Manager> account(manager);
    // AccountManager can emit authentication, session and device changes in
    // one transition. LicenseManager invalidates on each signal, so perform
    // the check only after the transition has finished. Its busy guard joins
    // duplicate queued checks without starting duplicate network requests.
    const auto ensure = [account] {
        if (account && account->isAuthenticated()) (void)account->licenseManager()->ensure();
    };
    const auto auth = QObject::connect(manager, &Manager::authenticatedChanged, lifetime, ensure, Qt::QueuedConnection);
    const auto session = QObject::connect(manager, &Manager::loginSessionChanged, lifetime, ensure, Qt::QueuedConnection);
    const auto device = QObject::connect(manager, &Manager::deviceInfoChanged, lifetime, ensure, Qt::QueuedConnection);
    if (!auth || !session || !device
        || (manager->isAuthenticated() && !QMetaObject::invokeMethod(lifetime, ensure, Qt::QueuedConnection))) {
        QObject::disconnect(auth); QObject::disconnect(session); QObject::disconnect(device);
        return false;
    }
    return true;
}

AppsAccountAdapter::AppsAccountAdapter(Manager *manager, Publish publish, OpenExternal openExternal, QObject *parent)
    : QObject(parent), manager_(manager), publish_(std::move(publish)), openExternal_(std::move(openExternal)) {
    if (!manager || manager->thread() != QThread::currentThread() || thread() != QThread::currentThread() || !publish_)
        throw std::invalid_argument("Account adapter requires an owner-thread manager and snapshot receiver");
    const auto changed = [this] { scheduleSnapshot(); };
    connect(manager, &Manager::activeViewChanged, this, changed);
    connect(manager, &Manager::stateChanged, this, changed);
    connect(manager, &Manager::loadingChanged, this, changed);
    connect(manager, &Manager::restoringSessionChanged, this, changed);
    connect(manager, &Manager::authenticatedChanged, this, changed);
    connect(manager, &Manager::deviceInfoChanged, this, changed);
    connect(manager, &Manager::loginSessionChanged, this, changed);
    connect(manager, &Manager::loginChallengeChanged, this, changed);
    connect(manager, &Manager::signUpChallengeChanged, this, changed);
    connect(manager, &Manager::errorChanged, this, changed);
    connect(manager, &Manager::sessionStorageErrorChanged, this, changed);
    connect(manager->account(), &iisacc::accounts::Account::changed, this, changed);
    scheduleSnapshot();
}

void AppsAccountAdapter::scheduleSnapshot() {
    if (scheduled_) return;
    scheduled_ = true;
    if (!QMetaObject::invokeMethod(this, [this] { scheduled_ = false; publishSnapshot(); }, Qt::QueuedConnection)) {
        scheduled_ = false;
        publishSnapshot();
    }
}

void AppsAccountAdapter::publishSnapshot() {
    if (!manager_) return;
    Snapshot value;
    value.loading = manager_->isLoading();
    value.restoring = manager_->isRestoringSession();
    value.authenticated = manager_->isAuthenticated();
    if (manager_->activeView() != Manager::View::Closed) {
        if (value.authenticated) value.screen = presentation::Screen::account;
        else if (manager_->activeView() == Manager::View::SignUp) value.screen = presentation::Screen::signup;
        else if (manager_->state() == Manager::State::AwaitingEmailCode) value.screen = presentation::Screen::verifyLogin;
        else value.screen = presentation::Screen::login;
    }
    const auto signup = manager_->signUpChallenge(), login = manager_->loginChallenge();
    value.signupCodeRequested = !signup.isEmpty();
    value.challengeEmail = utf8((value.screen == presentation::Screen::signup ? signup : login).value("email").toString());
    const auto *account = manager_->account();
    value.displayName = utf8(account->displayLabel());
    value.accountEmail = utf8(account->email());
    value.accountUserId = utf8(account->userId());
    value.membership = utf8(account->toVariantMap().value("societyCloudMembership").toString());
    value.error = utf8(manager_->errorString());
    value.storageError = utf8(manager_->sessionStorageError());
    publish_(std::move(value));
}

bool AppsAccountAdapter::execute(const AppsAccountCommand &command) {
    if (!manager_ || thread() != QThread::currentThread()) return false;
    switch (command.kind) {
    case Kind::show:
        if (manager_->isAuthenticated()) manager_->showAccount();
        else manager_->showLogin();
        return true;
    case Kind::navigate:
        switch (command.screen) {
        case presentation::Screen::closed: manager_->closeView(); break;
        case presentation::Screen::signup: manager_->showSignUp(); break;
        case presentation::Screen::account: manager_->showAccount(); break;
        case presentation::Screen::login: case presentation::Screen::verifyLogin: manager_->showLogin(); break;
        }
        return true;
    case Kind::login: return manager_->loginWithPassword(text(command.first), text(command.second));
    case Kind::requestSignup: return manager_->requestSignUp(registration(command.registration));
    case Kind::completeSignup: return manager_->completeSignUp(registration(command.registration), text(command.first));
    case Kind::verifyLogin: return manager_->verifyEmailCode(text(command.first));
    case Kind::resendLoginCode: return manager_->resendEmailCode();
    case Kind::refresh: return manager_->refresh();
    case Kind::logout: return manager_->logout();
    case Kind::changeSignupEmail: manager_->clear(); return true;
    case Kind::manageAccount: case Kind::openTerms:
        if (!openExternal_) return false;
        openExternal_(utf8(manager_->serviceUrl().resolved(QUrl(command.kind == Kind::manageAccount
            ? QStringLiteral("/Account") : QStringLiteral("/BuisnessInfo/TermsOfService"))).toString(QUrl::FullyEncoded)));
        return true;
    }
    return false;
}
