#include "Society/Native/AppsMainViewModel.h"

#include <algorithm>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
void check(bool condition, const char *message) {
    if (!condition) throw std::runtime_error(message);
}
}

int main() {
    using Command = AppsMainCommand;
    using Effect = AppsMainEffect;
    using Phase = AppsInstallPhase;
    AppsMainViewModel vm;

    check(vm.accountLabel.get().empty() && !vm.accountReady.get(), "account actions wait for the service and supplied strings");
    check(vm.execute({.kind = Command::Kind::accountAction}).kind == Effect::Kind::none,
          "an unavailable account service must not open an unconnected screen");
    (void)vm.execute({.kind = Command::Kind::accountState, .text = "Sign in", .accountReady = true});
    check(vm.execute({.kind = Command::Kind::accountAction}).kind == Effect::Kind::account,
          "opening the account is an explicit effect");
    (void)vm.execute({.kind = Command::Kind::accountState, .text = "Account", .accountReady = true, .accountAuthenticated = true});
    check(vm.accountLabel.get() == "Account" && vm.accountAuthenticated.get(), "an authenticated session changes the account entry label");
    (void)vm.execute({.kind = Command::Kind::accountState, .text = "Sign in", .accountReady = true});
    check(vm.accountLabel.get() == "Sign in" && !vm.accountAuthenticated.get(), "logout restores the sign-in entry");

    Command catalogue{.kind = Command::Kind::catalogue};
    catalogue.products = {
        {"dreamscapes", "Dreamscapes", "Images", "Available", "Install", "iisacc", false, true},
        {"congregation", "Congregation", "Canvas", "Installed", "Open", "iisacc", true, true},
        {"unsupported", "Unsupported", "", "Unavailable", "", "iisacc", false, false}};
    check(vm.execute(catalogue).kind == Effect::Kind::none, "observing a catalogue must not perform an action");
    check(vm.visibleProducts.get().size() == 3 && vm.selectedId.get() == "dreamscapes", "the first visible product is selected");
    check(vm.heading.get() == "All apps" && vm.actionText.get() == "Install", "All apps exposes the selected installation action");
    check(vm.catalogWidth.get() == 380 && vm.detailWidth.get() == 390 && vm.searchWidth.get() == 205,
          "the default desktop layout follows the reference column and search widths");
    check(vm.toolbarLeadingWidth.get() == 661 && vm.bodyHeight.get() == 664,
          "the reference toolbar reserves its leading region and the remaining window height");
    check(vm.execute({.kind = Command::Kind::primaryAction}).kind == Effect::Kind::install, "install requires an explicit action");
    {
        AppsMainViewModel choose;
        auto localCatalogue = catalogue;
        localCatalogue.products[0].chooseReleaseSource = true;
        localCatalogue.products[0].action = "Choose release folder";
        (void)choose.execute(localCatalogue);
        check(choose.execute({.kind = Command::Kind::primaryAction}).kind == Effect::Kind::chooseReleaseSource &&
              choose.detailExplanation.get().find("signed Dreamscapes release") != std::string::npos,
              "choosing the user-funded source is explicit and does not start an install");
        (void)choose.execute({.kind = Command::Kind::operation, .text = "Release folder rejected.",
                              .id = "dreamscapes", .phase = Phase::failed});
        check(choose.actionText.get() == "Choose release folder" &&
              choose.execute({.kind = Command::Kind::primaryAction}).kind == Effect::Kind::chooseReleaseSource,
              "a rejected release folder must offer a correctly labelled replacement action");
    }

    {
        AppsMainViewModel store;
        auto storeCatalogue = catalogue;
        storeCatalogue.products[0].action = "View in Microsoft Store";
        storeCatalogue.products[0].storeDistribution = true;
        (void)store.execute(storeCatalogue);
        check(store.detailStatus.get() == "Available in Microsoft Store" &&
              store.execute({.kind = Command::Kind::primaryAction}).kind == Effect::Kind::install,
              "a Store offer explains the external acquisition step");
        (void)store.execute({.kind = Command::Kind::operation, .text = "Finish in Store", .id = "dreamscapes", .phase = Phase::storeOpened});
        check(store.detailStatus.get() == "Store opened" &&
              store.execute({.kind = Command::Kind::primaryAction}).kind == Effect::Kind::refresh,
              "opening Store never reports the package as installed");
        storeCatalogue.products[0].installed = true;
        storeCatalogue.products[0].action = "Open";
        (void)store.execute(storeCatalogue);
        check(store.actionText.get() == "Open" && !store.uninstallVisible.get() &&
              store.execute({.kind = Command::Kind::primaryAction}).kind == Effect::Kind::open,
              "an observed Store package opens but never enters the macOS removal path");
    }

    {
        AppsMainViewModel removal;
        (void)removal.execute(catalogue);
        check(!removal.uninstallVisible.get(), "an uninstalled app has no remove action");
        (void)removal.execute({.kind = Command::Kind::requestUninstall});
        check(!removal.uninstallConfirmOpen.get(), "an unavailable remove action cannot open a confirmation");
        (void)removal.execute({.kind = Command::Kind::select, .text = "congregation"});
        check(removal.uninstallVisible.get(), "an installed product offers removal");
        check(removal.execute({.kind = Command::Kind::requestUninstall}).kind == Effect::Kind::none &&
              removal.uninstallConfirmOpen.get() && removal.uninstallTitle.get() == "Uninstall Congregation?",
              "requesting removal opens a confirmation without removing the app");
        (void)removal.execute({.kind = Command::Kind::cancelUninstall});
        check(!removal.uninstallConfirmOpen.get() &&
              removal.execute({.kind = Command::Kind::confirmUninstall}).kind == Effect::Kind::none,
              "cancellation cannot remove the product");
        (void)removal.execute({.kind = Command::Kind::requestUninstall});
        (void)removal.execute({.kind = Command::Kind::select, .text = "dreamscapes"});
        check(!removal.uninstallConfirmOpen.get() &&
              removal.execute({.kind = Command::Kind::confirmUninstall}).kind == Effect::Kind::none,
              "changing selection cancels a pending confirmation");
        (void)removal.execute({.kind = Command::Kind::select, .text = "congregation"});
        (void)removal.execute({.kind = Command::Kind::requestUninstall});
        const auto effect = removal.execute({.kind = Command::Kind::confirmUninstall});
        check(effect.kind == Effect::Kind::uninstall && effect.productId == "congregation" &&
              !removal.uninstallConfirmOpen.get(), "only confirmation requests removal of the chosen product");
        (void)removal.execute({.kind = Command::Kind::operation, .id = "dreamscapes", .phase = Phase::downloading});
        check(!removal.uninstallVisible.get(), "removal is unavailable while another operation is active");
    }

    {
        // A failed quit must retain the installed row. Only a later catalogue
        // observation of the absent bundle removes it from Installed.
        AppsMainViewModel observedRemoval;
        Command observed{.kind = Command::Kind::catalogue};
        observed.products = {{"dreamscapes", "Dreamscapes", "Images", "Installed", "Open", "iisacc", true, true}};
        (void)observedRemoval.execute(observed);
        (void)observedRemoval.execute({.kind = Command::Kind::installed});
        (void)observedRemoval.execute({.kind = Command::Kind::operation, .text = "Quit canceled.",
                                      .id = "dreamscapes", .phase = Phase::removeFailed});
        (void)observedRemoval.execute(observed);
        check(observedRemoval.visibleProducts.get().size() == 1 &&
              observedRemoval.detailStatus.get() == "Removal not completed",
              "failed removal must keep the installed product visible");
        observed.products[0].installed = false;
        observed.products[0].action = "Install";
        observed.products[0].status = "Available";
        (void)observedRemoval.execute(observed);
        check(observedRemoval.visibleProducts.get().size() == 1 &&
              observedRemoval.detailStatus.get() == "Removal not completed",
              "partial removal remains visible even after the executable is gone");
        (void)observedRemoval.execute({.kind = Command::Kind::operation, .id = "dreamscapes", .phase = Phase::idle});
        (void)observedRemoval.execute(observed);
        check(observedRemoval.visibleProducts.get().empty() && observedRemoval.selectedId.get().empty(),
              "the Installed list must remove a product whose app is actually absent");
    }

    {
        AppsMainViewModel installed;
        auto localCatalogue = catalogue;
        localCatalogue.products[0].installed = true;
        localCatalogue.products[0].action = "Open";
        localCatalogue.products[0].status = "Installed";
        localCatalogue.products[0].canChooseReleaseSource = true;
        localCatalogue.products[0].installedPath = "/Users/me/Applications/iisacc/iisacc Dreamscapes.app";
        (void)installed.execute(localCatalogue);
        check(installed.detailFootnote.get() == "Installed at: /Users/me/Applications/iisacc/iisacc Dreamscapes.app",
              "an installation in the user's Applications folder is not confused with the system folder");
        (void)installed.execute({.kind = Command::Kind::requestUninstall});
        check(installed.uninstallPrompt.get().find("ask it to quit") != std::string::npos,
              "the confirmation must disclose the normal quit request");
        (void)installed.execute({.kind = Command::Kind::cancelUninstall});
        check(installed.chooseReleaseSourceVisible.get() && installed.actionText.get() == "Open" &&
              installed.execute({.kind = Command::Kind::primaryAction}).kind == Effect::Kind::open,
              "an installed product keeps Open while offering a separate release-folder action");
        const auto selectSource = installed.execute({.kind = Command::Kind::chooseReleaseSource});
        check(selectSource.kind == Effect::Kind::chooseReleaseSource && selectSource.productId == "dreamscapes",
              "choosing the release folder is an explicit effect for the selected product");
        (void)installed.execute({.kind = Command::Kind::operation, .id = "dreamscapes", .phase = Phase::verifying});
        check(!installed.chooseReleaseSourceVisible.get() &&
              installed.execute({.kind = Command::Kind::chooseReleaseSource}).kind == Effect::Kind::none,
              "a release source cannot be changed during an active update");
    }

    (void)vm.execute({.kind = Command::Kind::search, .text = "  CANVAS "});
    check(vm.visibleProducts.get().size() == 1 && vm.selectedId.get() == "congregation", "search matches a case-folded description");
    check(vm.execute({.kind = Command::Kind::primaryAction}).kind == Effect::Kind::open, "installed products dispatch open");
    catalogue.products[1].updateAvailable = true;
    catalogue.products[1].action = "Update";
    catalogue.products[1].status = "Update available";
    (void)vm.execute(catalogue);
    check(vm.actionText.get() == "Update" && vm.detailFootnote.get().find("close and reopen") != std::string::npos,
          "an available update explains the automatic restart");
    {
        AppsMainViewModel self;
        auto selfCatalogue = catalogue;
        selfCatalogue.products[1].id = "society";
        selfCatalogue.products[1].name = "Society";
        (void)self.execute(selfCatalogue);
        (void)self.execute({.kind = Command::Kind::select, .text = "society"});
        check(self.detailFootnote.get().find("close and reopen") != std::string::npos,
              "a Society self-update explains its automatic restart");
    }
    check(vm.execute({.kind = Command::Kind::primaryAction}).kind == Effect::Kind::update,
          "an installed update offer requests an update rather than launching the product");
    (void)vm.execute({.kind = Command::Kind::operation, .text = "Checking for updates", .id = "congregation", .phase = Phase::checkingUpdate});
    check(!vm.actionVisible.get() && vm.execute({.kind = Command::Kind::primaryAction}).kind == Effect::Kind::none,
          "a release recheck does not offer an unsupported cancellation");
    (void)vm.execute({.kind = Command::Kind::operation, .text = "The update was scheduled.", .id = "congregation", .phase = Phase::handedOff});
    check(vm.detailStatus.get() == "Update scheduled" && vm.execute({.kind = Command::Kind::primaryAction}).kind == Effect::Kind::refresh,
          "a scheduled update does not claim application completed");
    (void)vm.execute({.kind = Command::Kind::operation, .text = "Quit the app first.", .id = "congregation", .phase = Phase::failed});
    check(vm.actionText.get() == "Try again" && vm.execute({.kind = Command::Kind::primaryAction}).kind == Effect::Kind::update,
          "an update failure remains retryable without opening the old app");
    (void)vm.execute({.kind = Command::Kind::operation, .id = "congregation", .phase = Phase::idle});
    catalogue.products[1].updateAvailable = false;
    catalogue.products[1].action = "Open";
    catalogue.products[1].status = "Installed";
    (void)vm.execute(catalogue);
    (void)vm.execute({.kind = Command::Kind::installed});
    (void)vm.execute({.kind = Command::Kind::search, .text = "dream"});
    check(vm.visibleProducts.get().empty() && vm.selectedId.get().empty(), "installed filtering and search cannot retain a hidden selection");
    check(vm.execute({.kind = Command::Kind::primaryAction}).kind == Effect::Kind::none, "hidden results cannot be activated");
    (void)vm.execute({.kind = Command::Kind::search, .text = ""});
    check(vm.heading.get() == "Installed" && vm.visibleProducts.get().size() == 1, "Installed contains only observed installations");

    (void)vm.execute({.kind = Command::Kind::all});
    (void)vm.execute({.kind = Command::Kind::select, .text = "dreamscapes"});
    (void)vm.execute({.kind = Command::Kind::operation, .text = "Downloading · 48%", .id = "dreamscapes", .phase = Phase::downloading});
    check(vm.detailStatus.get() == "Downloading · 48%" && vm.actionText.get() == "Cancel", "download state is visible and cancellable");
    check(vm.execute({.kind = Command::Kind::primaryAction}).kind == Effect::Kind::cancel, "cancel is an explicit effect");
    (void)vm.execute({.kind = Command::Kind::operation, .text = "Verifying app", .id = "dreamscapes", .phase = Phase::verifying});
    check(!vm.actionVisible.get(), "verification does not expose a duplicate install action");
    (void)vm.execute({.kind = Command::Kind::operation, .text = "Starting the update worker", .id = "dreamscapes", .phase = Phase::handingOff});
    check(vm.detailStatus.get() == "Starting update" && !vm.actionVisible.get(),
          "starting the update worker remains distinct from completed application");
    (void)vm.execute({.kind = Command::Kind::operation, .text = "The update was scheduled.", .id = "dreamscapes", .phase = Phase::handedOff});
    check(vm.detailStatus.get() == "Update scheduled" && vm.actionText.get() == "Check again", "scheduling is not presented as completed installation");
    check(vm.execute({.kind = Command::Kind::primaryAction}).kind == Effect::Kind::refresh, "checking again only requests observation");
    (void)vm.execute({.kind = Command::Kind::installed});
    check(vm.visibleProducts.get().size() == 1 && vm.visibleProducts.get()[0].id == "congregation", "handoff must not fabricate an installation");

    (void)vm.execute({.kind = Command::Kind::all});
    (void)vm.execute({.kind = Command::Kind::select, .text = "dreamscapes"});
    (void)vm.execute({.kind = Command::Kind::operation, .text = "Network unavailable", .id = "dreamscapes", .phase = Phase::failed});
    check(vm.detailStatus.get() == "Installation failed" && vm.actionText.get() == "Try again", "failure retains a retry action");
    check(vm.execute({.kind = Command::Kind::primaryAction}).kind == Effect::Kind::install, "retry requests the real install path");
    (void)vm.execute({.kind = Command::Kind::select, .text = "unsupported"});
    check(!vm.actionVisible.get() && vm.execute({.kind = Command::Kind::primaryAction}).kind == Effect::Kind::none, "unsupported products cannot be installed");

    (void)vm.execute({.kind = Command::Kind::resize, .width = 480, .height = 400});
    check(vm.compact.get() && vm.catalogWidth.get() > 0 && vm.detailWidth.get() > 0, "narrow windows retain both catalogue and detail content");
    check(vm.toolbarLeadingWidth.get() == 124 && vm.toolbarSearchWidth.get() < 300 && vm.bodyHeight.get() == 344,
          "the minimum window keeps the toolbar actions clear of the native window controls");
    (void)vm.execute({.kind = Command::Kind::search, .text = "apps query"});
    (void)vm.execute({.kind = Command::Kind::storagePage});
    check(vm.storagePage.get() && vm.toolbarQuery.get().empty(), "Storage starts with its own query");
    (void)vm.execute({.kind = Command::Kind::storageSearch, .text = "file query"});
    (void)vm.execute({.kind = Command::Kind::appsPage});
    check(vm.appsPage.get() && vm.toolbarQuery.get() == "apps query", "returning to Apps restores its query");
    (void)vm.execute({.kind = Command::Kind::storagePage});
    check(vm.toolbarQuery.get() == "file query", "returning to Storage restores its query");
    (void)vm.execute({.kind = Command::Kind::appsPage});
    (void)vm.execute({.kind = Command::Kind::search, .text = "nothing matches"});
    check(vm.emptyTitle.get() == "No apps found" && !vm.hasSelection.get(), "empty search has a distinct state");
    (void)vm.execute({.kind = Command::Kind::search, .text = ""});
    (void)vm.execute({.kind = Command::Kind::all});
    (void)vm.execute({.kind = Command::Kind::select, .text = "dreamscapes"});
    (void)vm.execute({.kind = Command::Kind::operation, .text = "Installing Dreamscapes…", .id = "dreamscapes", .phase = Phase::installing});
    check(vm.detailStatus.get() == "Installing Dreamscapes…" && !vm.actionVisible.get(),
          "managed installation stays in the app and cannot be cancelled midway");
    check(vm.detailFootnote.get().find("system installer") == std::string::npos,
          "managed installation must not ask the user to operate a separate installer");
    catalogue.products[0].installed = true;
    catalogue.products[0].action = "Open";
    catalogue.products[0].status = "Installed";
    (void)vm.execute(catalogue);
    check(vm.detailStatus.get() == "Installing Dreamscapes…" && !vm.actionVisible.get(),
          "observing a partially written bundle must not finish an active installation");
    (void)vm.execute({.kind = Command::Kind::operation, .text = "Dreamscapes is ready.", .id = "dreamscapes", .phase = Phase::idle});
    (void)vm.execute(catalogue);
    check(vm.detailStatus.get() == "Installed" && vm.actionText.get() == "Open",
          "a completed installation observed on disk exposes Open");
    catalogue.products[0].installed = false;
    catalogue.products[0].action = "Install";
    catalogue.products[0].status = "Available";
    (void)vm.execute(catalogue);
    (void)vm.execute({.kind = Command::Kind::operation, .text = "Package installation failed", .id = "dreamscapes", .phase = Phase::failed});
    catalogue.products[0].installed = true;
    catalogue.products[0].action = "Open";
    catalogue.products[0].status = "Installed";
    (void)vm.execute(catalogue);
    check(vm.detailStatus.get() == "Installation failed" && vm.actionText.get() == "Open",
          "a partial app observed after failure must not erase the failure");

    // Local notifications derive from observed events and never act on them.
    {
        AppsMainViewModel notices;
        check(!notices.hasNotifications.get() && notices.notificationsHeight.get() == 96,
              "the notification list starts empty with the compact popover height");
        Command observed{.kind = Command::Kind::catalogue};
        observed.products = {
            {"dreamscapes", "Dreamscapes", "Images", "Available", "Install", "iisacc", false, true},
            {"congregation", "Congregation", "Canvas", "Installed", "Open", "iisacc", true, true}};
        (void)notices.execute(observed);
        check(notices.notifications.get().empty(), "apps already on the device at startup are not announced");
        observed.products[0].installed = true;
        observed.products[0].status = "Installed";
        check(notices.execute(observed).kind == Effect::Kind::none, "a notification is not an effect");
        check(notices.notifications.get().size() == 1 &&
              notices.notifications.get().front().message == "Dreamscapes was installed on this device.",
              "a newly observed installation is announced once");
        (void)notices.execute(observed);
        check(notices.notifications.get().size() == 1, "an unchanged catalogue does not repeat a notice");
        observed.products[1].updateAvailable = true;
        observed.products[1].status = "Update 0.3.0 available";
        (void)notices.execute(observed);
        check(notices.notifications.get().front().source == "Congregation" &&
              notices.notifications.get().front().message == "Update 0.3.0 available.",
              "an update offer is announced newest first with its version");
        (void)notices.execute({.kind = Command::Kind::operation, .text = "Verification failed.", .id = "congregation", .phase = Phase::failed});
        check(notices.notifications.get().size() == 3 && notices.notifications.get().front().message == "Verification failed.",
              "a failed operation is announced with the product name");
        (void)notices.execute({.kind = Command::Kind::accountState, .text = "Account", .accountReady = true, .accountAuthenticated = true});
        (void)notices.execute({.kind = Command::Kind::accountState, .text = "Sign in", .accountReady = true});
        check(notices.notifications.get().front().source == "Society account", "signing out is announced");
        Command license{.kind = Command::Kind::license, .text = "Dreamscapes", .id = "dreamscapes"};
        license.license = society::notifications::AppsLicenseState::licensed;
        const auto before = notices.notifications.get().size();
        (void)notices.execute(license);
        check(notices.notifications.get().size() == before, "the first successful license check is not news");
        license.license = society::notifications::AppsLicenseState::notOwned;
        (void)notices.execute(license);
        check(notices.notifications.get().front().message == "This Society account has no Dreamscapes license.",
              "losing a license is announced");
        check(notices.notificationsLabel.get() == "Notifications, " + std::to_string(notices.notifications.get().size()),
              "the button's accessible name includes the count");
        check(notices.notificationsHeight.get() <= notices.bodyHeight.get() && notices.notificationsListHeight.get() > 0,
              "the popover height is bounded by the window body");
        const auto id = notices.notifications.get().back().id;
        (void)notices.execute({.kind = Command::Kind::dismissNotification, .id = id});
        check(std::none_of(notices.notifications.get().begin(), notices.notifications.get().end(),
                           [&](const auto &entry) { return entry.id == id; }), "dismiss removes only the selected row");
        (void)notices.execute({.kind = Command::Kind::clearNotifications});
        check(notices.notifications.get().empty() && !notices.hasNotifications.get() && notices.notificationsHeight.get() == 96,
              "clear all empties the list and restores the empty height");
    }
}
