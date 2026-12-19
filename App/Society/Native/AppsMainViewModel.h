#pragma once

#include <LVUI>
#include <iiGUI>
#include <iiSDKCore>

#include "../Notifications/AppsNotificationFeed.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

/// Immutable catalogue observation supplied by the application boundary.
/// An image is shared read-only; this value has no filesystem or launch authority.
struct AppsMainProduct final {
    std::string id, name, description, status, action, publisher;
    bool installed = false, available = false;
    std::shared_ptr<const ii::gui::RasterImage> icon;
    bool selected = false, hasIcon = false;
    bool updateAvailable = false;
    bool chooseReleaseSource = false;
    // Installed products retain Open and expose source selection separately.
    bool canChooseReleaseSource = false;
    // Store installations are observed and activated by Windows; they are
    // never targets for Society's direct directory update or removal worker.
    bool storeDistribution = false;
    // The observed path is presentation data only, never removal authority.
    std::string installedPath;
    friend bool operator==(const AppsMainProduct &, const AppsMainProduct &) = default;
};

/// A visible notification row. The feed assigns a stable, unique id.
using AppsMainNotification = society::notifications::AppsNotificationEntry;

/// The installer reports stages independently of whether an app is installed.
enum class AppsInstallPhase { idle, checkingUpdate, downloading, verifying, installing, removing, handingOff, handedOff, storeOpened, failed, removeFailed, openFailed };

/// A single input to the UI-thread state transition. Callers own all external
/// work and pass value snapshots; unused fields carry no authority.
struct AppsMainCommand final {
    enum class Kind { catalogue, unavailable, search, all, installed, select, operation, primaryAction, chooseReleaseSource, resize, refresh,
                      accountState, accountAction, appsPage, storagePage, storageSearch,
                      license, dismissNotification, clearNotifications, requestUninstall, cancelUninstall, confirmUninstall };
    Kind kind = Kind::catalogue;
    std::vector<AppsMainProduct> products;
    std::string text, id;
    AppsInstallPhase phase = AppsInstallPhase::idle;
    double width = 0, height = 0;
    bool accountReady = false;
    bool accountAuthenticated = false;
    /// Used only by Kind::license; text carries the product display name.
    society::notifications::AppsLicenseState license = society::notifications::AppsLicenseState::unknown;
};

/// A requested effect, returned to the external coordinator without executing it.
struct AppsMainEffect final {
    enum class Kind { none, install, update, open, cancel, refresh, account, uninstall, chooseReleaseSource };
    Kind kind = Kind::none;
    std::string productId;
};

/// Presentation state for Society 0.1.0. The owner serializes execute calls on
/// the UI thread and supplies callbacks to the view; no platform service, other
/// execution object, or mutable external state is owned by this model.
struct AppsMainViewModel final {
    ii::core::Observable<std::vector<AppsMainProduct>> visibleProducts;
    ii::core::Observable<std::string> selectedId, query, heading{"All apps"}, version;
    ii::core::Observable<std::string> toolbarQuery;
    ii::core::Observable<std::string> subtitle{"Find and install iisacc apps on this device."};
    ii::core::Observable<std::string> emptyTitle, emptyDescription;
    ii::core::Observable<std::string> detailName, detailDescription, detailStatus, detailExplanation;
    ii::core::Observable<std::string> detailPublisher, detailFootnote, actionText;
    ii::core::Observable<std::string> accountLabel;
    ii::core::Observable<std::shared_ptr<const ii::gui::RasterImage>> detailIcon;
    ii::core::Observable<bool> allActive{true}, installedActive{false}, hasProducts{false};
    ii::core::Observable<bool> hasSelection{false}, detailHasIcon{false}, actionVisible{false};
    ii::core::Observable<bool> compact{false}, canBrowse{false}, canRetryCatalogue{false};
    ii::core::Observable<bool> accountReady{false}, accountAuthenticated{false};
    ii::core::Observable<bool> uninstallVisible{false}, uninstallConfirmOpen{false};
    ii::core::Observable<bool> chooseReleaseSourceVisible{false};
    ii::core::Observable<std::string> uninstallTitle, uninstallPrompt;
    ii::core::Observable<bool> appsPage{true}, storagePage{false};
    ii::core::Observable<double> viewportWidth{1100}, viewportHeight{720}, bodyHeight{664};
    ii::core::Observable<double> contentWidth{842}, catalogWidth{380}, detailWidth{390};
    ii::core::Observable<double> listHeight{300}, detailHeight{420}, searchWidth{205};
    // The leading region reserves the host-owned window controls and contracts
    // when the window is narrow. The toolbar itself owns no platform controls.
    ii::core::Observable<double> toolbarLeadingWidth{661};
    ii::core::Observable<double> toolbarDragWidth{537}, toolbarSearchWidth{300};
    // Local notification list shown by the toolbar popover, newest first.
    ii::core::Observable<std::vector<AppsMainNotification>> notifications;
    ii::core::Observable<bool> hasNotifications{false};
    ii::core::Observable<std::string> notificationsLabel{"Notifications"};
    ii::core::Observable<double> notificationsHeight{96}, notificationsListHeight{0};
    std::shared_ptr<const lvui::IconSource> iconSource;
    std::shared_ptr<ii::gui::NativeViewSource> storageSource;

    /// These ports are installed by the external coordinator and borrowed by
    /// the generated view for its lifetime. Invoking them is a UI event only.
    std::function<void()> showAll, showInstalled, primaryAction, retryCatalogue, openAccount, openNotifications;
    std::function<void()> chooseReleaseSource = [] {};
    std::function<void()> requestUninstall = [] {}, cancelUninstall = [] {}, confirmUninstall = [] {};
    // A detached preview has no navigation coordinator; activating either
    // button is inert until the host installs its event handlers.
    std::function<void()> showAppsPage = [] {}, showStoragePage = [] {};
    std::function<ii::core::Result<bool>(const ii::gui::WidgetInput &)> dragWindow;
    std::function<void(const std::string &)> searchChanged;
    std::function<void()> clearNotifications = [] {};
    std::function<std::function<void()>(const std::string &)> dismissNotification =
        [](const std::string &) { return std::function<void()>([] {}); };
    std::function<std::function<void()>(const std::string &)> selectProduct;

    /// Apply one input and return any requested effect. No I/O is performed.
    /// Invalid, hidden, unsupported or busy actions return Kind::none.
    [[nodiscard]] AppsMainEffect execute(const AppsMainCommand &command);

private:
    std::vector<AppsMainProduct> products_;
    bool installedOnly_ = false;
    bool catalogueAvailable_ = true;
    std::string operationId_, operationMessage_;
    std::string pendingUninstallId_;
    AppsInstallPhase phase_ = AppsInstallPhase::idle;
    std::string storageSearch_;
    society::notifications::AppsNotificationFeed feed_;
};
