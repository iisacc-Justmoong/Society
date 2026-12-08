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
    if (command.kind == Kind::primaryAction) {
        const auto selected = std::find_if(visibleProducts.get().begin(), visibleProducts.get().end(),
            [&](const auto &product) { return product.id == selectedId.get(); });
        if (selected == visibleProducts.get().end() || !actionVisible.get()) return {};
        if (selected->id == operationId_) {
            if (phase_ == AppsInstallPhase::downloading) return {Effect::cancel, selected->id};
            if (phase_ == AppsInstallPhase::handedOff || phase_ == AppsInstallPhase::storeOpened) return {Effect::refresh, selected->id};
        }
        return {selected->installed ? Effect::open : Effect::install, selected->id};
    }
    if (command.kind == Kind::refresh) return {Effect::refresh, {}};
    if (command.kind == Kind::accountAction)
        return {accountReady.get() ? Effect::account : Effect::none, {}};
    switch (command.kind) {
    case Kind::catalogue:
        products_ = command.products;
        catalogueAvailable_ = true;
        // A bundle can appear before the package engine has finished writing it.
        // Only an inactive or completed handoff may be resolved by observation.
        if (phase_ != AppsInstallPhase::failed && phase_ != AppsInstallPhase::downloading &&
            phase_ != AppsInstallPhase::verifying && phase_ != AppsInstallPhase::installing &&
            phase_ != AppsInstallPhase::handingOff && !operationId_.empty() && std::any_of(products_.begin(), products_.end(), [&](const auto &product) {
                return product.id == operationId_ && product.installed;
            })) {
            operationId_.clear();
            operationMessage_.clear();
            phase_ = AppsInstallPhase::idle;
        }
        break;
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
        break;
    case Kind::resize:
        viewportWidth.set(std::max(0.0, command.width));
        viewportHeight.set(std::max(0.0, command.height));
        break;
    case Kind::accountState:
        accountReady.set(command.accountReady);
        if (!command.text.empty()) accountLabel.set(command.text);
        break;
    case Kind::primaryAction:
    case Kind::refresh:
    case Kind::accountAction: break;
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
            if (installedOnly_ && !product.installed) continue;
            if (!needle.empty() && folded(product.name + " " + product.description + " " + product.publisher).find(needle) == std::string::npos) continue;
            visible.push_back(product);
        }
    }
    auto selected = selectedId.get();
    if (std::none_of(visible.begin(), visible.end(), [&](const auto &product) { return product.id == selected; }))
        selected = visible.empty() ? std::string{} : visible.front().id;
    selectedId.set(selected);
    for (auto &product : visible) {
        product.selected = product.id == selected;
        product.hasIcon = bool(product.icon);
        if (product.id == operationId_) {
            if (phase_ == AppsInstallPhase::downloading || phase_ == AppsInstallPhase::verifying ||
                phase_ == AppsInstallPhase::installing || phase_ == AppsInstallPhase::handingOff)
                product.status = operationMessage_;
            else if (phase_ == AppsInstallPhase::handedOff) product.status = "Installer opened";
            else if (phase_ == AppsInstallPhase::storeOpened) product.status = "Store opened";
            else if (phase_ == AppsInstallPhase::failed) product.status = "Installation failed";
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
    std::string explanation = hasItem && found->installed ? "This app is ready to open on this device."
        : hasItem && found->available ? "The latest release is available for this device."
        : hasItem ? found->status : "";
    std::string footnote = hasItem && found->installed ? "Only apps detected on this device are shown here."
        : hasItem && found->available ? "After verification, follow any system authorization prompts."
        : "Availability depends on the published release and platform.";
    std::string action = hasItem ? found->action : "";
    bool showAction = hasItem && found->available;
    const bool busy = phase_ == AppsInstallPhase::downloading || phase_ == AppsInstallPhase::verifying ||
        phase_ == AppsInstallPhase::installing || phase_ == AppsInstallPhase::handingOff;
    if (hasItem && found->id == operationId_) {
        switch (phase_) {
        case AppsInstallPhase::downloading:
            status = operationMessage_; explanation = "Downloading the release for this device.";
            footnote = "You can cancel while the download is in progress."; action = "Cancel"; showAction = true; break;
        case AppsInstallPhase::verifying:
            status = "Verifying package"; explanation = "Checking the downloaded package before installation.";
            footnote = "Installation starts only after verification succeeds."; action.clear(); showAction = false; break;
        case AppsInstallPhase::installing:
            status = operationMessage_; explanation = "Society is installing the verified app.";
            footnote = "macOS may ask for administrator permission. Keep Society open until installation completes.";
            action.clear(); showAction = false; break;
        case AppsInstallPhase::handingOff:
            status = "Opening installer"; explanation = "Handing the verified package to the system installer.";
            footnote = "Complete installation in the system installer."; action.clear(); showAction = false; break;
        case AppsInstallPhase::handedOff:
            status = "Installer opened"; explanation = operationMessage_;
            footnote = "Installation is confirmed only after this app is detected."; action = "Check again"; showAction = true; break;
        case AppsInstallPhase::storeOpened:
            status = "Store opened"; explanation = operationMessage_;
            footnote = "Installation is confirmed only after this app is detected."; action = "Check again"; showAction = true; break;
        case AppsInstallPhase::failed:
            status = "Installation failed"; explanation = operationMessage_;
            footnote = found->installed ? "An app was found after the failed installation; check it before use."
                : "Installation stops if verification or authorization fails.";
            action = found->installed ? "Open" : "Try again";
            showAction = found->available; break;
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
    visibleProducts.set(std::move(visible));
    return {};
}
