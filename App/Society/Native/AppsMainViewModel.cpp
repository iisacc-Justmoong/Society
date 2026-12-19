#include "AppsMainViewModel.h"

#include <algorithm>
#include <utility>

namespace {
/// Match the existing product catalogue's ASCII identifiers without claiming
/// locale-aware folding; UTF-8 bytes outside ASCII remain unchanged.
std::string folded(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char character) {
        return static_cast<char>(character >= 'A' && character <= 'Z' ? character + ('a' - 'A') : character);
    });
    return value;
}
}

AppsMainEffect AppsMainViewModel::execute(const AppsMainCommand &command) {
    using Kind = AppsMainCommand::Kind;
    using Effect = AppsMainEffect::Kind;
    const auto busyNow = [&] {
        return phase_ == AppsInstallPhase::checkingUpdate || phase_ == AppsInstallPhase::downloading ||
            phase_ == AppsInstallPhase::verifying || phase_ == AppsInstallPhase::installing || phase_ == AppsInstallPhase::removing ||
            phase_ == AppsInstallPhase::handingOff;
    };
    if (command.kind == Kind::cancelUninstall) {
        pendingUninstallId_.clear(); uninstallConfirmOpen.set(false); return {};
    }
    if (command.kind == Kind::requestUninstall) {
        const auto selected = std::find_if(visibleProducts.get().begin(), visibleProducts.get().end(),
            [&](const auto &product) { return product.id == selectedId.get(); });
        if (!uninstallVisible.get() || busyNow() || selected == visibleProducts.get().end()) return {};
        pendingUninstallId_ = selected->id;
        uninstallTitle.set("Uninstall " + selected->name + "?");
        uninstallPrompt.set("Society will permanently remove the installed app files. If it is open, Society will ask it to quit.\n"
                            "Your files and settings remain on this Mac.");
        uninstallConfirmOpen.set(true);
        return {};
    }
    if (command.kind == Kind::confirmUninstall) {
        const auto id = pendingUninstallId_;
        const bool allowed = uninstallConfirmOpen.get() && !busyNow() && !id.empty() && id == selectedId.get() &&
            std::any_of(visibleProducts.get().begin(), visibleProducts.get().end(), [&](const auto &product) {
                return product.id == id && product.installed && !product.storeDistribution && (id == "congregation" || id == "dreamscapes");
            });
        pendingUninstallId_.clear(); uninstallConfirmOpen.set(false);
        return allowed ? AppsMainEffect{Effect::uninstall, id} : AppsMainEffect{};
    }
    if (command.kind == Kind::primaryAction) {
        if (uninstallConfirmOpen.get()) return {};
        const auto selected = std::find_if(visibleProducts.get().begin(), visibleProducts.get().end(),
            [&](const auto &product) { return product.id == selectedId.get(); });
        if (selected == visibleProducts.get().end() || !actionVisible.get()) return {};
        if (selected->id == operationId_) {
            if (phase_ == AppsInstallPhase::downloading) return {Effect::cancel, selected->id};
            if (phase_ == AppsInstallPhase::handedOff || phase_ == AppsInstallPhase::storeOpened) return {Effect::refresh, selected->id};
        }
        return {selected->chooseReleaseSource ? Effect::chooseReleaseSource : selected->updateAvailable ? Effect::update
                                              : selected->installed ? Effect::open : Effect::install, selected->id};
    }
    if (command.kind == Kind::chooseReleaseSource) {
        if (uninstallConfirmOpen.get() || busyNow()) return {};
        const auto selected = std::find_if(visibleProducts.get().begin(), visibleProducts.get().end(),
            [&](const auto &product) { return product.id == selectedId.get(); });
        return selected != visibleProducts.get().end() && selected->canChooseReleaseSource
            ? AppsMainEffect{Effect::chooseReleaseSource, selected->id} : AppsMainEffect{};
    }
    if (command.kind == Kind::refresh) return {Effect::refresh, {}};
    if (command.kind == Kind::accountAction)
        return {accountReady.get() ? Effect::account : Effect::none, {}};
    const auto productName = [&](const std::string &id) {
        const auto found = std::find_if(products_.begin(), products_.end(), [&](const auto &product) { return product.id == id; });
        return found == products_.end() || found->name.empty() ? id : found->name;
    };
    switch (command.kind) {
    case Kind::catalogue: {
        products_ = command.products;
        std::vector<society::notifications::AppsProductObservation> observed;
        observed.reserve(products_.size());
        for (const auto &product : products_)
            observed.push_back({product.id, product.name, product.status, product.installed, product.updateAvailable});
        (void)feed_.observeCatalogue(observed);
        catalogueAvailable_ = true;
        // A bundle can appear before the package engine has finished writing it.
        // Only an inactive or completed handoff may be resolved by observation.
        if (phase_ != AppsInstallPhase::failed && phase_ != AppsInstallPhase::removeFailed && phase_ != AppsInstallPhase::checkingUpdate && phase_ != AppsInstallPhase::downloading &&
            phase_ != AppsInstallPhase::verifying && phase_ != AppsInstallPhase::installing && phase_ != AppsInstallPhase::removing &&
            phase_ != AppsInstallPhase::handingOff && !operationId_.empty() && std::any_of(products_.begin(), products_.end(), [&](const auto &product) {
                return product.id == operationId_ && product.installed && !product.updateAvailable;
            })) {
            operationId_.clear();
            operationMessage_.clear();
            phase_ = AppsInstallPhase::idle;
        }
        break;
    }
    case Kind::unavailable: catalogueAvailable_ = false; break;
    case Kind::search:
        query.set(command.text);
        if (appsPage.get()) toolbarQuery.set(command.text);
        break;
    case Kind::storageSearch:
        storageSearch_ = command.text;
        if (storagePage.get()) toolbarQuery.set(command.text);
        break;
    case Kind::appsPage:
        appsPage.set(true); storagePage.set(false); toolbarQuery.set(query.get());
        break;
    case Kind::storagePage:
        appsPage.set(false); storagePage.set(true); toolbarQuery.set(storageSearch_);
        break;
    case Kind::all: installedOnly_ = false; break;
    case Kind::installed: installedOnly_ = true; break;
    case Kind::select:
        if (std::any_of(visibleProducts.get().begin(), visibleProducts.get().end(),
                [&](const auto &product) { return product.id == command.text; }))
            selectedId.set(command.text);
        break;
    case Kind::operation:
        operationId_ = command.id;
        operationMessage_ = command.text;
        phase_ = command.phase;
        if (command.phase == AppsInstallPhase::failed || command.phase == AppsInstallPhase::removeFailed || command.phase == AppsInstallPhase::openFailed)
            (void)feed_.observeFailure(productName(command.id), command.text);
        break;
    case Kind::resize:
        viewportWidth.set(std::max(0.0, command.width));
        viewportHeight.set(std::max(0.0, command.height));
        break;
    case Kind::accountState:
        accountReady.set(command.accountReady);
        accountAuthenticated.set(command.accountReady && command.accountAuthenticated);
        if (!command.text.empty()) accountLabel.set(command.text);
        (void)feed_.observeAccount(command.accountReady, command.accountReady && command.accountAuthenticated);
        break;
    case Kind::license:
        if (!command.id.empty())
            (void)feed_.observeLicense(command.text.empty() ? productName(command.id) : command.text, command.id, command.license);
        break;
    case Kind::dismissNotification: (void)feed_.dismiss(command.id); break;
    case Kind::clearNotifications: (void)feed_.clear(); break;
    case Kind::primaryAction:
    case Kind::chooseReleaseSource:
    case Kind::refresh:
    case Kind::accountAction:
    case Kind::requestUninstall:
    case Kind::cancelUninstall:
    case Kind::confirmUninstall: break;
    }

    allActive.set(!installedOnly_);
    installedActive.set(installedOnly_);
    heading.set(installedOnly_ ? "Installed" : "All apps");
    subtitle.set(installedOnly_ ? "Apps installed on this device." : "Find and install iisacc apps on this device.");

    const auto text = query.get();
    const auto first = text.find_first_not_of(" \t\r\n");
    const auto last = text.find_last_not_of(" \t\r\n");
    const auto needle = first == std::string::npos ? std::string{} : folded(text.substr(first, last - first + 1));
    std::vector<AppsMainProduct> visible;
    if (catalogueAvailable_ || installedOnly_) {
        for (const auto &product : products_) {
            // A partially removed app may lose its executable before cleanup
            // finishes. Keep its failure visible until the user leaves it.
            if (installedOnly_ && !product.installed &&
                !(phase_ == AppsInstallPhase::removeFailed && product.id == operationId_)) continue;
            if (!needle.empty() && folded(product.name + " " + product.description + " " + product.publisher).find(needle) == std::string::npos) continue;
            visible.push_back(product);
        }
    }
    auto selected = selectedId.get();
    if (std::none_of(visible.begin(), visible.end(), [&](const auto &product) { return product.id == selected; }))
        selected = visible.empty() ? std::string{} : visible.front().id;
    selectedId.set(selected);
    if (!pendingUninstallId_.empty() && (selected != pendingUninstallId_ ||
        std::none_of(visible.begin(), visible.end(), [&](const auto &product) {
            return product.id == pendingUninstallId_ && product.installed;
        }))) {
        pendingUninstallId_.clear();
        uninstallConfirmOpen.set(false);
    }
    for (auto &product : visible) {
        product.selected = product.id == selected;
        product.hasIcon = bool(product.icon);
        if (product.id == operationId_) {
            if (phase_ == AppsInstallPhase::checkingUpdate || phase_ == AppsInstallPhase::downloading || phase_ == AppsInstallPhase::verifying ||
                phase_ == AppsInstallPhase::installing || phase_ == AppsInstallPhase::removing || phase_ == AppsInstallPhase::handingOff)
                product.status = operationMessage_;
            else if (phase_ == AppsInstallPhase::handedOff) product.status = "Update scheduled";
            else if (phase_ == AppsInstallPhase::storeOpened) product.status = "Store opened";
            else if (phase_ == AppsInstallPhase::failed) product.status = product.updateAvailable ? "Update not completed" : "Installation failed";
            else if (phase_ == AppsInstallPhase::removeFailed) product.status = "Removal not completed";
            else if (phase_ == AppsInstallPhase::openFailed) product.status = "Could not open app";
        }
    }

    const auto found = std::find_if(visible.begin(), visible.end(), [&](const auto &product) { return product.id == selected; });
    const bool hasItem = found != visible.end();
    hasProducts.set(!visible.empty());
    hasSelection.set(hasItem);
    detailName.set(hasItem ? found->name : "");
    detailDescription.set(hasItem ? found->description : "");
    detailPublisher.set(hasItem ? found->publisher : "");
    detailIcon.set(hasItem ? found->icon : std::shared_ptr<const ii::gui::RasterImage>{});
    detailHasIcon.set(hasItem && found->hasIcon);
    std::string status = hasItem && !found->installed && found->available ? "Ready to install" : hasItem ? found->status : "";
    std::string explanation = hasItem && found->id == "society" ? "Society is running on this device."
        : hasItem && found->installed ? "This app is ready to open on this device."
        : hasItem && found->available ? "The latest release is available for this device."
        : hasItem ? found->status : "";
    std::string footnote = hasItem && found->installed ? "Only apps detected on this device are shown here."
        : hasItem && found->available ? "After verification, follow any system authorization prompts."
        : "Availability depends on the published release and platform.";
    if (hasItem && found->installed && !found->storeDistribution && !found->installedPath.empty())
        footnote = "Installed at: " + found->installedPath;
    if (hasItem && found->storeDistribution && !found->installed) {
        status = "Available in Microsoft Store";
        explanation = "Open the Store page to install this app.";
        footnote = "Society confirms installation when Windows detects the package.";
    } else if (hasItem && found->storeDistribution && !found->available) {
        explanation = "Windows detected this package, but Society could not identify an app to open.";
    }
    std::string action = hasItem ? found->action : "";
    if (hasItem && found->chooseReleaseSource) {
        explanation = "Choose your own folder containing the signed Dreamscapes release.";
        footnote = "Society verifies the publisher and release files before using them.";
    }
    if (hasItem && found->updateAvailable) {
        explanation = "A newer release is available for this device.";
        footnote = found->id == "society" ? "Society will close and reopen to finish the update."
                                          : "Society will close and reopen the app to apply its update.";
    }
    bool showAction = hasItem && found->available && !found->action.empty();
    const bool busy = phase_ == AppsInstallPhase::checkingUpdate || phase_ == AppsInstallPhase::downloading || phase_ == AppsInstallPhase::verifying ||
        phase_ == AppsInstallPhase::installing || phase_ == AppsInstallPhase::removing || phase_ == AppsInstallPhase::handingOff;
    uninstallVisible.set(hasItem && found->installed && !found->storeDistribution && !busy &&
                         (found->id == "congregation" || found->id == "dreamscapes"));
    chooseReleaseSourceVisible.set(hasItem && found->canChooseReleaseSource && !busy);
    if (hasItem && found->id == operationId_) {
        switch (phase_) {
        case AppsInstallPhase::checkingUpdate:
            status = "Checking for updates"; explanation = "Checking the current release before retrying.";
            footnote = "No application files have been changed yet."; action.clear(); showAction = false; break;
        case AppsInstallPhase::downloading:
            status = operationMessage_; explanation = found->id == "dreamscapes"
                ? "Copying the release from your selected folder." : "Downloading the release for this device.";
            footnote = "You can cancel while the transfer is in progress."; action = "Cancel"; showAction = true; break;
        case AppsInstallPhase::verifying:
            status = "Verifying app"; explanation = "Checking the downloaded application before installation.";
            footnote = "Installation starts only after verification succeeds."; action.clear(); showAction = false; break;
        case AppsInstallPhase::installing:
            status = operationMessage_; explanation = found->updateAvailable
                ? "Society is applying the verified incremental update." : "Society is installing the verified app.";
            footnote = "The app is available after verification and the operation complete.";
            action.clear(); showAction = false; break;
        case AppsInstallPhase::removing:
            status = operationMessage_; explanation = "Society is closing the app and uninstalling its files.";
            footnote = "Your files and settings remain on this Mac."; action.clear(); showAction = false; break;
        case AppsInstallPhase::handingOff:
            status = "Starting update"; explanation = "Starting Society's update worker.";
            footnote = "The update is not complete until the installed app is verified."; action.clear(); showAction = false; break;
        case AppsInstallPhase::handedOff:
            status = "Update scheduled"; explanation = operationMessage_;
            footnote = "The update is confirmed only after the installed version is checked."; action = "Check again"; showAction = true; break;
        case AppsInstallPhase::storeOpened:
            status = "Store opened"; explanation = operationMessage_;
            footnote = "Installation is confirmed only after this app is detected."; action = "Check again"; showAction = true; break;
        case AppsInstallPhase::failed:
            if (found->chooseReleaseSource) {
                status = "Release folder unavailable"; explanation = operationMessage_;
                footnote = "Choose another signed release folder."; action = "Choose release folder"; showAction = found->available; break;
            }
            status = found->updateAvailable ? "Update not completed" : "Installation failed"; explanation = operationMessage_;
            footnote = found->updateAvailable ? "Check the app and try again. The update is not yet confirmed."
                : found->installed ? "An app was found after the failed installation; check it before use."
                : "Installation stops if verification or authorization fails.";
            action = found->updateAvailable ? "Try again" : found->installed ? "Open" : "Try again";
            showAction = found->available; break;
        case AppsInstallPhase::removeFailed:
            status = "Removal not completed"; explanation = operationMessage_;
            footnote = "Your files and settings remain on this Mac.";
            action = found->action; showAction = found->available; break;
        case AppsInstallPhase::openFailed:
            status = "Could not open app"; explanation = operationMessage_;
            footnote = "Check the installation and try again."; action = "Try again"; showAction = found->available; break;
        case AppsInstallPhase::idle: break;
        }
    } else if (busy && hasItem && !found->installed) {
        showAction = false;
    }
    detailStatus.set(status);
    detailExplanation.set(hasItem ? explanation : "");
    detailFootnote.set(hasItem ? footnote : "");
    actionText.set(action);
    actionVisible.set(showAction);
    const bool unavailable = !catalogueAvailable_ && !installedOnly_;
    emptyTitle.set(unavailable ? "Could not load apps" : !needle.empty() ? "No apps found"
        : installedOnly_ ? "No apps installed yet" : "No apps to show");
    emptyDescription.set(unavailable ? "Check your connection, then try again." : !needle.empty() ? "Try another search or clear the search field."
        : installedOnly_ ? "Browse iisacc apps and install one to get started." : "Apps will appear here.");
    canBrowse.set(installedOnly_ && visible.empty() && needle.empty());
    canRetryCatalogue.set(unavailable);

    const double width = viewportWidth.get(), height = viewportHeight.get();
    // The Figma toolbar is 56 high, with a 661-wide leading region at its
    // reference size. Preserve space for the operating-system controls while
    // allowing the 300-wide search and two actions to fit at the minimum width.
    bodyHeight.set(std::max(0.0, height - 56.0));
    toolbarLeadingWidth.set(std::clamp(width - 414.0, 124.0, 661.0));
    toolbarDragWidth.set(std::max(0.0, toolbarLeadingWidth.get() - 124.0));
    toolbarSearchWidth.set(std::clamp(width - toolbarLeadingWidth.get() - 114.0, 0.0, 300.0));
    compact.set(width < 900.0);
    const double content = std::max(0.0, width - (compact.get() ? 0.0 : 210.0) - 48.0);
    contentWidth.set(content);
    detailWidth.set(compact.get() ? content : std::min(390.0, content));
    catalogWidth.set(compact.get() ? content : std::min(380.0, std::max(0.0, content - detailWidth.get() - 56.0)));
    searchWidth.set(std::min(205.0, catalogWidth.get()));
    detailHeight.set(420.0);
    listHeight.set(std::max(104.0, std::min(height - 250.0, double(visible.size()) * 116.0)));

    // The popover keeps its title and empty notice at the top. Rows scroll
    // inside a list that never exceeds the window body.
    const auto &entries = feed_.entries();
    const auto count = entries.size();
    hasNotifications.set(count > 0);
    notificationsLabel.set(count == 0 ? "Notifications" : "Notifications, " + std::to_string(count));
    const double maximum = std::max(96.0, std::min(420.0, bodyHeight.get() - 24.0));
    const double wanted = count == 0 ? 96.0 : 32.0 + 28.0 + 12.0 + double(count) * 72.0;
    notificationsHeight.set(std::min(maximum, wanted));
    notificationsListHeight.set(count == 0 ? 0.0 : std::max(0.0, notificationsHeight.get() - 72.0));
    notifications.set(entries);
    visibleProducts.set(std::move(visible));
    return {};
}
