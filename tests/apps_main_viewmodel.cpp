#include "Society/Native/AppsMainViewModel.h"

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
    (void)vm.execute({.kind = Command::Kind::accountState, .text = "Account", .accountReady = true});
    check(vm.accountLabel.get() == "Account", "an authenticated session changes the account entry label");
    (void)vm.execute({.kind = Command::Kind::accountState, .text = "Sign in", .accountReady = true});
    check(vm.accountLabel.get() == "Sign in", "logout restores the sign-in entry");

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

    (void)vm.execute({.kind = Command::Kind::search, .text = "  CANVAS "});
    check(vm.visibleProducts.get().size() == 1 && vm.selectedId.get() == "congregation", "search matches a case-folded description");
    check(vm.execute({.kind = Command::Kind::primaryAction}).kind == Effect::Kind::open, "installed products dispatch open");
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
    (void)vm.execute({.kind = Command::Kind::operation, .text = "Verifying package", .id = "dreamscapes", .phase = Phase::verifying});
    check(!vm.actionVisible.get(), "verification does not expose a duplicate install action");
    (void)vm.execute({.kind = Command::Kind::operation, .text = "Opening the system installer", .id = "dreamscapes", .phase = Phase::handingOff});
    check(vm.detailStatus.get() == "Opening installer" && !vm.actionVisible.get(),
          "opening the verified installer remains distinct from verification and installation");
    (void)vm.execute({.kind = Command::Kind::operation, .text = "Complete setup in the system installer.", .id = "dreamscapes", .phase = Phase::handedOff});
    check(vm.detailStatus.get() == "Installer opened" && vm.actionText.get() == "Check again", "handoff is not presented as completed installation");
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
}
