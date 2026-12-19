#include "AppsMain.generated.h"
#include <iiGUI>
#include <iiGUI/CompiledViewSource.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <source_location>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
void check(bool condition, const char *message) {
    if (!condition) throw std::runtime_error(message);
}
template<class T> T take(ii::core::Result<T> result, const std::source_location location = std::source_location::current()) {
    if (!result) {
        auto message = std::to_string(location.line()) + ": " + result.error().message;
        if (result.error().cause) {
            try { std::rethrow_exception(result.error().cause); }
            catch (const std::exception &error) { message += ": "; message += error.what(); }
        }
        throw std::runtime_error(message);
    }
    return std::move(*result);
}
void good(ii::core::Result<void> result, const std::source_location location = std::source_location::current()) {
    if (!result) {
        auto message = std::to_string(location.line()) + ": " + result.error().message;
        if (result.error().cause) {
            try { std::rethrow_exception(result.error().cause); }
            catch (const std::exception &error) { message += ": "; message += error.what(); }
        }
        throw std::runtime_error(message);
    }
}
/// Captures image geometry while exercising the real generated LVUI tree.
struct Device final : ii::gui::PaintDevice {
    std::vector<ii::gui::ImageRun> images;
    std::vector<ii::gui::Panel> panels;
    ii::gui::PaintCapabilities capabilities() const noexcept override {
        return {.api = ii::gui::GraphicsApi::vulkan, .hardware = true, .native_api = true,
                .backdrop = true, .shadow = true, .content_transform = true, .scene_sources = true};
    }
    ii::core::Result<void> begin_frame(const ii::gui::PaintFrameInfo &) override { images.clear(); panels.clear(); return {}; }
    ii::core::Result<void> begin_scene(const ii::gui::PaintSceneInfo &) override { return {}; }
    ii::core::Result<void> end_scene() override { return {}; }
    ii::core::Result<void> begin_layer(const ii::gui::PaintLayerInfo &) override { return {}; }
    ii::core::Result<void> draw_panels(std::span<const ii::gui::Panel> value) override {
        panels.insert(panels.end(), value.begin(), value.end()); return {};
    }
    ii::core::Result<void> draw_text(std::span<const ii::gui::TextRun>) override { return {}; }
    ii::core::Result<void> draw_images(std::span<const ii::gui::ImageRun> value) override {
        images.insert(images.end(), value.begin(), value.end()); return {};
    }
    ii::core::Result<void> end_layer() override { return {}; }
    ii::core::Result<void> present() override { return {}; }
    void abort_frame() noexcept override {}
};
/// Loads the authored notification icon while keeping other test icons inert.
struct Icons final : lvui::IconSource {
    Icons() {
        std::ifstream source(std::string(SOCIETY_NATIVE_RESOURCE_ROOT) + "/titlebar/notifications.svg", std::ios::binary);
        const std::string data{std::istreambuf_iterator<char>(source), std::istreambuf_iterator<char>()};
        if (data.empty()) throw std::runtime_error("the Figma notification icon resource is missing");
        notification = std::make_shared<const lvui::IconAsset>(lvui::IconAsset{data});
    }
    lvui::IconResult<std::shared_ptr<const lvui::IconAsset>> resolve(std::string_view name) const override {
        return name == "notifications" ? notification : image;
    }
    std::uint64_t revision() const noexcept override { return 1; }
    std::shared_ptr<const lvui::IconAsset> image =
        std::make_shared<const lvui::IconAsset>(lvui::IconAsset{R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="12" height="12"/>)svg"});
    std::shared_ptr<const lvui::IconAsset> notification;
};
}

int main() {
    using View = lvui_generated::AppsMain;
    const auto options = View::options();
    check(options.title == "Society" && options.size.width == 1100 && options.size.height == 720,
          "the native window must start with the Figma Society dimensions");
    const auto image = take(ii::gui::rgba_image(2, 2, std::vector<std::uint8_t>(16, 255)));
    auto device = std::make_shared<Device>();
    std::shared_ptr<View::Scope> scope;
    std::shared_ptr<ii::gui::PaintView> view;
    std::vector<AppsMainEffect> effects;
    int dragRequests = 0;
    view = take(ii::gui::PaintView::create(device, [&](auto &builder) {
        return View::build(builder, {}, [&](auto &value) {
            auto &vm = value.backend_0;
            vm.iconSource = std::make_shared<Icons>();
            vm.storageSource = ii::gui::compiled_view_source([](ii::gui::WidgetBuilder &builder) -> ii::core::Result<void> {
                auto root = builder.label({}, "storage-test-root", {.text = "Storage"});
                if (!root) return std::unexpected(root.error());
                return {};
            });
            AppsMainCommand catalogue{.kind = AppsMainCommand::Kind::catalogue};
            catalogue.products = {{"dreamscapes", "Dreamscapes", "Images", "Available", "Install", "iisacc", false, true, image},
                                  {"congregation", "Congregation", "Canvas", "Installed", "Open", "iisacc", true, true, image}};
            (void)vm.execute(catalogue);
            vm.showAll = [&vm] { (void)vm.execute({.kind = AppsMainCommand::Kind::all}); };
            vm.showInstalled = [&vm] { (void)vm.execute({.kind = AppsMainCommand::Kind::installed}); };
            vm.showAppsPage = [&vm] { (void)vm.execute({.kind = AppsMainCommand::Kind::appsPage}); };
            vm.showStoragePage = [&vm] { (void)vm.execute({.kind = AppsMainCommand::Kind::storagePage}); };
            vm.searchChanged = [&vm](const std::string &text) { (void)vm.execute({.kind = AppsMainCommand::Kind::search, .text = text}); };
            vm.selectProduct = [&vm](const std::string &id) {
                return [&vm, id] { (void)vm.execute({.kind = AppsMainCommand::Kind::select, .text = id}); };
            };
            vm.primaryAction = [&vm, &effects] { effects.push_back(vm.execute({.kind = AppsMainCommand::Kind::primaryAction})); };
            vm.chooseReleaseSource = [&vm, &effects] { effects.push_back(vm.execute({.kind = AppsMainCommand::Kind::chooseReleaseSource})); };
            vm.requestUninstall = [&vm] { (void)vm.execute({.kind = AppsMainCommand::Kind::requestUninstall}); };
            vm.cancelUninstall = [&vm] { (void)vm.execute({.kind = AppsMainCommand::Kind::cancelUninstall}); };
            vm.confirmUninstall = [&vm, &effects] { effects.push_back(vm.execute({.kind = AppsMainCommand::Kind::confirmUninstall})); };
            vm.retryCatalogue = [] {};
            vm.openAccount = [&vm, &effects] { effects.push_back(vm.execute({.kind = AppsMainCommand::Kind::accountAction})); };
            vm.dragWindow = [&dragRequests](const ii::gui::WidgetInput &input) -> ii::core::Result<bool> {
                if (input.kind != ii::gui::WidgetInputKind::pointer_down || !(input.buttons & 1u)) return false;
                ++dragRequests;
                return true;
            };
            vm.clearNotifications = [&vm] { (void)vm.execute({.kind = AppsMainCommand::Kind::clearNotifications}); };
            vm.dismissNotification = [&vm](const std::string &id) {
                return [&vm, id] { (void)vm.execute({.kind = AppsMainCommand::Kind::dismissNotification, .id = id}); };
            };
            vm.openNotifications = [&view] {
                const auto anchor = take(view->find("apps010-notifications"));
                const auto popup = take(view->find("apps010-notifications-popover"));
                if (take(popup.snapshot()).opened) good(popup.close_popup());
                else good(popup.open_for(anchor, 0, 22));
            };
        }, &scope);
    }, View::appearance()));
    (void)scope->backend_0.execute({.kind = AppsMainCommand::Kind::resize, .width = 1100, .height = 720});
    good(view->paint({1100, 720}));
    const auto toolbar = take(take(view->find("apps010-toolbar")).snapshot());
    const auto toolbarSearch = take(take(view->find("apps010-toolbar-search")).snapshot());
    const auto notifications = take(take(view->find("apps010-notifications")).snapshot());
    const auto avatar = take(take(view->find("apps010-toolbar-account")).snapshot());
    check(std::abs(toolbar.bounds.height - 56) < 0.01 && std::abs(toolbarSearch.bounds.width - 300) < 0.01,
          "the toolbar and its search field must match the reference dimensions");
    check(toolbarSearch.bounds.x + toolbarSearch.bounds.width <= notifications.bounds.x &&
          notifications.bounds.x + notifications.bounds.width <= avatar.bounds.x &&
          avatar.bounds.x + avatar.bounds.width <= 1100,
          "the search, notifications and account controls must not overlap");
    const bool notificationDrawn = std::any_of(device->images.begin(), device->images.end(), [&](const auto &run) {
        if (!run.image || std::abs(run.bounds.width - 18) > 0.01 || std::abs(run.bounds.height - 18) > 0.01 ||
            run.bounds.x < notifications.bounds.x || run.bounds.y < notifications.bounds.y ||
            run.bounds.x + run.bounds.width > notifications.bounds.x + notifications.bounds.width + 0.01 ||
            run.bounds.y + run.bounds.height > notifications.bounds.y + notifications.bounds.height + 0.01) return false;
        const auto pixels = run.image->rgba();
        for (std::size_t i = 0; i + 3 < pixels.size(); i += 4)
            if (pixels[i + 3] && pixels[i + 1] > pixels[i] + 20) return true;
        return false;
    });
    check(notificationDrawn, "the original notification asset must draw green pixels at 18 by 18 inside its button");
    good(view->input({.kind = ii::gui::WidgetInputKind::pointer_down, .x = 200, .y = 28, .buttons = 1}));
    good(view->input({.kind = ii::gui::WidgetInputKind::pointer_up, .x = 200, .y = 28}));
    check(dragRequests == 1, "a primary press on the empty title bar must request a window drag");
    good(take(view->find("society-page-storage")).activate());
    check(scope->backend_0.storagePage.get() && !scope->backend_0.appsPage.get(), "Storage must activate in the same window");
    good(take(view->find("society-page-apps")).activate());
    check(scope->backend_0.appsPage.get() && !scope->backend_0.storagePage.get(), "Apps must be reachable from Storage");
    good(take(view->find("apps010-notifications")).activate());
    check(take(take(view->find("apps010-notifications-popover")).snapshot()).opened,
          "the notifications control must open its popover");
    good(take(view->find("apps010-notifications")).activate());
    check(!take(take(view->find("apps010-notifications-popover")).snapshot()).opened,
          "the notifications control must close its popover");
    good(take(view->find("apps010-notifications")).activate());
    good(view->paint({1100, 720}));
    check(take(take(view->find("apps010-notifications-empty")).snapshot()).visible &&
          !take(take(view->find("apps010-notifications-clear")).snapshot()).visible,
          "an empty notification list must show its empty notice without Clear all");
    (void)scope->backend_0.execute({.kind = AppsMainCommand::Kind::operation, .text = "The package could not be verified.",
                                    .id = "dreamscapes", .phase = AppsInstallPhase::failed});
    (void)scope->backend_0.execute({.kind = AppsMainCommand::Kind::operation, .id = "dreamscapes", .phase = AppsInstallPhase::idle});
    good(view->paint({1100, 720}));
    check(scope->backend_0.notifications.get().size() == 1 && scope->backend_0.notificationsLabel.get() == "Notifications, 1",
          "a failed installation must appear in the notification list and the button name");
    check(!take(take(view->find("apps010-notifications-empty")).snapshot()).visible &&
          take(take(view->find("apps010-notifications-clear")).snapshot()).visible,
          "a non-empty list must replace the empty notice with Clear all");
    const auto popover = take(take(view->find("apps010-notifications-popover")).snapshot());
    check(popover.opened && popover.bounds.height >= 96, "the popover must stay open and grow for its rows");
    const auto firstId = scope->backend_0.notifications.get().front().id;
    const auto notificationRows = take(view->find("apps010-notification-rows"));
    check(take(take(notificationRows.keyed_content_item(firstId, "apps010-notification-message")).snapshot()).text ==
          "The package could not be verified.", "a row must render the notification message");
    good(take(notificationRows.keyed_content_item(firstId, "apps010-notification-dismiss")).activate());
    check(scope->backend_0.notifications.get().empty(), "dismissing a row must remove that notification");
    (void)scope->backend_0.execute({.kind = AppsMainCommand::Kind::operation, .text = "The app could not be opened.",
                                    .id = "congregation", .phase = AppsInstallPhase::openFailed});
    (void)scope->backend_0.execute({.kind = AppsMainCommand::Kind::operation, .id = "congregation", .phase = AppsInstallPhase::idle});
    good(view->paint({1100, 720}));
    good(take(view->find("apps010-notifications-clear")).activate());
    check(scope->backend_0.notifications.get().empty() && !scope->backend_0.hasNotifications.get(),
          "Clear all must empty the notification list");
    good(view->paint({1100, 720}));
    check(take(take(view->find("apps010-notifications-popover")).snapshot()).opened,
          "clearing the list must keep the popover open");
    good(take(view->find("apps010-notifications")).activate());
    good(take(view->find("apps010-toolbar-search.editor")).focus());
    good(view->input({.kind = ii::gui::WidgetInputKind::text, .text = "Canvas"}));
    check(scope->backend_0.query.get() == "Canvas" && scope->backend_0.visibleProducts.get().size() == 1,
          "editing the toolbar search must filter the same catalogue as the existing search");
    (void)scope->backend_0.execute({.kind = AppsMainCommand::Kind::search, .text = ""});
    (void)scope->backend_0.execute({.kind = AppsMainCommand::Kind::select, .text = "dreamscapes"});
    good(view->paint({1100, 720}));
    const auto heading = take(take(view->find("apps010-heading")).snapshot());
    const auto search = take(take(view->find("apps010-search")).snapshot());
    check(heading.bounds.y + heading.bounds.height <= search.bounds.y, "search must follow the heading without overlap");
    check(take(take(view->find("apps010-all")).snapshot()).visible, "All apps navigation must be available");
    // LVUI numbers generated conditional hosts as siblings are added. Locate
    // the branch by the authored catalogue it contains, not by that number.
    std::optional<ii::gui::Widget> displayedBranch;
    for (int index = 0; index != 256 && !displayedBranch; ++index) {
        auto candidate = view->find("@lvui/conditional/" + std::to_string(index));
        if (candidate && candidate->content_item("catalog@2/apps010-catalog")) displayedBranch = *candidate;
    }
    check(displayedBranch.has_value(), "the displayed catalogue branch must exist");
    const auto branch = *displayedBranch;
    const auto catalog = take(take(branch.content_item("catalog@2/apps010-catalog")).snapshot());
    const auto detail = take(take(branch.content_item("detail@3/apps010-detail")).snapshot());
    check(catalog.bounds.x + catalog.bounds.width <= detail.bounds.x, "catalogue and detail must not overlap");
    good(take(branch.content_item("detail@3/apps010-action")).activate());
    check(effects.size() == 1 && effects.back().kind == AppsMainEffect::Kind::install,
          "the displayed action must dispatch the selected product");
    (void)scope->backend_0.execute({.kind = AppsMainCommand::Kind::operation, .text = "Starting the update worker",
                                    .id = "dreamscapes", .phase = AppsInstallPhase::handingOff});
    check(take(take(branch.content_item("detail@3/apps010-status")).snapshot()).text == "Starting update" &&
          !take(take(branch.content_item("detail@3/apps010-action")).snapshot()).visible,
          "the rendered handoff-in-progress state must prevent a duplicate install");
    (void)scope->backend_0.execute({.kind = AppsMainCommand::Kind::operation, .id = "dreamscapes", .phase = AppsInstallPhase::idle});
    const auto rows = take(branch.content_item("catalog@2/apps010-products"));
    good(take(rows.keyed_content_item("congregation", "catalog@2/apps010-select")).activate());
    check(scope->backend_0.selectedId.get() == "congregation", "activating a product card must select its own product");
    good(view->paint({1100, 720}));
    check(take(take(branch.content_item("detail@3/apps010-uninstall")).snapshot()).visible,
          "the installed product exposes its LVUI uninstall action");
    const auto priorEffects = effects.size();
    good(take(branch.content_item("detail@3/apps010-uninstall")).activate());
    good(view->paint({1100, 720}));
    check(scope->backend_0.uninstallConfirmOpen.get() && effects.size() == priorEffects,
          "the uninstall action opens confirmation without performing removal");
    const auto confirmation = take(view->find("apps010-uninstall-confirmation"));
    const auto uninstall = take(confirmation.popup_content("apps010-uninstall-confirmation.action-0"));
    check(take(uninstall.snapshot()).text == "Uninstall", "the confirmation names actual uninstallation");
    good(uninstall.activate());
    check(effects.size() == priorEffects + 1 && effects.back().kind == AppsMainEffect::Kind::uninstall &&
          effects.back().productId == "congregation" && !scope->backend_0.uninstallConfirmOpen.get(),
          "the rendered confirmation button dispatches exactly one removal for the selected product");
    good(take(branch.content_item("detail@3/apps010-uninstall")).activate());
    good(take(confirmation.popup_content("apps010-uninstall-confirmation.action-1")).activate());
    check(effects.size() == priorEffects + 1 && !scope->backend_0.uninstallConfirmOpen.get(),
          "the rendered cancel button closes the confirmation without dispatching removal");
    good(take(view->find("apps010-installed")).activate());
    check(scope->backend_0.visibleProducts.get().size() == 1 && scope->backend_0.selectedId.get() == "congregation",
          "Installed must filter by observed installation");
    good(view->paint({1100, 720}));
    good(take(branch.content_item("detail@3/apps010-action")).activate());
    check(effects.back().kind == AppsMainEffect::Kind::open, "the selected installed app must open");
    const bool artworkMatches = std::any_of(device->images.begin(), device->images.end(), [&](const auto &run) {
        return run.image == image && std::abs(run.bounds.width - 56) < 0.01 &&
            std::abs(run.bounds.height - 56) < 0.01 && std::abs(run.radius - 8) < 0.01;
    });
    if (!artworkMatches) {
        std::string details;
        for (const auto &run : device->images)
            details += " [source=" + std::to_string(run.image == image) + ", width=" + std::to_string(run.bounds.width) +
                ", height=" + std::to_string(run.bounds.height) + ", radius=" + std::to_string(run.radius) + "]";
        throw std::runtime_error("the supplied product artwork must render at the referenced size and corner radius:" + details);
    }
    (void)scope->backend_0.execute({.kind = AppsMainCommand::Kind::accountState, .text = "Sign in", .accountReady = true});
    good(take(view->find("apps010-toolbar-account")).activate());
    check(effects.back().kind == AppsMainEffect::Kind::account, "the toolbar avatar must request the account screen");
    good(take(view->find("apps010-account")).activate());
    check(effects.back().kind == AppsMainEffect::Kind::account, "the account entry must request the account screen");

    // A managed source is chosen independently of Open, using the rendered
    // LVUI button rather than a fabricated package-installer handoff.
    AppsMainCommand sourceCatalogue{.kind = AppsMainCommand::Kind::catalogue};
    sourceCatalogue.products = {{"dreamscapes", "Dreamscapes", "Images", "Installed", "Open", "iisacc", true, true, image}};
    sourceCatalogue.products[0].canChooseReleaseSource = true;
    (void)scope->backend_0.execute(sourceCatalogue);
    (void)scope->backend_0.execute({.kind = AppsMainCommand::Kind::select, .text = "dreamscapes"});
    good(view->paint({1100, 720}));
    const auto sourceButton = take(branch.content_item("detail@3/apps010-choose-release-source"));
    const auto sourceBounds = take(sourceButton.snapshot());
    const auto openBounds = take(take(branch.content_item("detail@3/apps010-action")).snapshot());
    check(sourceBounds.visible && openBounds.visible &&
          openBounds.bounds.x + openBounds.bounds.width <= sourceBounds.bounds.x,
          "Open and release-folder selection must be visible without overlapping");
    good(sourceButton.activate());
    check(effects.back().kind == AppsMainEffect::Kind::chooseReleaseSource && effects.back().productId == "dreamscapes",
          "the release-folder button requests the selected app's explicit source chooser");
    AppsMainCommand restoredCatalogue{.kind = AppsMainCommand::Kind::catalogue};
    restoredCatalogue.products = {{"dreamscapes", "Dreamscapes", "Images", "Available", "Install", "iisacc", false, true, image},
                                  {"congregation", "Congregation", "Canvas", "Installed", "Open", "iisacc", true, true, image}};
    (void)scope->backend_0.execute(restoredCatalogue);
    (void)scope->backend_0.execute({.kind = AppsMainCommand::Kind::select, .text = "congregation"});
    good(view->paint({1100, 720}));

    // Selection and a mouse-focused editor remain usable without drawing the
    // keyboard focus outline; keyboard navigation makes that outline visible.
    const auto outline = [&](const ii::gui::Widget &widget) {
        const auto bounds = take(widget.snapshot()).bounds;
        good(view->paint({1100, 720}));
        return std::any_of(device->panels.begin(), device->panels.end(), [&](const auto &panel) {
            return panel.stroke_width > 0 && panel.top.alpha > 0 &&
                std::abs(panel.bounds.x - bounds.x) < 2 && std::abs(panel.bounds.y - bounds.y) < 2 &&
                std::abs(panel.bounds.width - bounds.width) < 2 && std::abs(panel.bounds.height - bounds.height) < 2;
        });
    };
    const auto press = [&](const ii::gui::Widget &widget, float inset) {
        const auto bounds = take(widget.snapshot()).bounds;
        good(view->input({.kind = ii::gui::WidgetInputKind::pointer_down,
                          .x = bounds.x + inset, .y = bounds.y + bounds.height / 2, .buttons = 1}));
    };
    const auto release = [&](const ii::gui::Widget &widget, float inset) {
        const auto bounds = take(widget.snapshot()).bounds;
        good(view->input({.kind = ii::gui::WidgetInputKind::pointer_up,
                          .x = bounds.x + inset, .y = bounds.y + bounds.height / 2}));
    };
    const auto installedNav = take(view->find("apps010-installed"));
    press(installedNav, 8);
    check(take(installedNav.interaction()).pressed, "pointer down must retain the distinct pressed state");
    release(installedNav, 8);
    check(scope->backend_0.installedActive.get() && take(installedNav.snapshot()).focused && !outline(installedNav),
          "a selected navigation row must not draw keyboard focus after a pointer click");
    good(view->input({.kind = ii::gui::WidgetInputKind::key_down, .key = ii::gui::WidgetKey::space}));
    check(outline(installedNav), "keyboard activation must display the focused navigation outline");
    good(view->input({.kind = ii::gui::WidgetInputKind::key_up, .key = ii::gui::WidgetKey::space}));
    good(view->input({.kind = ii::gui::WidgetInputKind::key_down, .key = ii::gui::WidgetKey::tab}));
    const auto accountNav = take(view->find("apps010-account"));
    check(take(accountNav.snapshot()).focused && outline(accountNav), "Tab must move the visible focus to the next navigation item");

    const auto selectedCard = take(rows.keyed_content_item("congregation", "catalog@2/apps010-select"));
    press(selectedCard, 12); release(selectedCard, 12);
    check(scope->backend_0.selectedId.get() == "congregation" && take(selectedCard.snapshot()).focused && !outline(selectedCard),
          "selecting a product card by pointer must not draw a keyboard focus outline");
    good(view->input({.kind = ii::gui::WidgetInputKind::key_down, .key = ii::gui::WidgetKey::space}));
    check(outline(selectedCard), "keyboard activation must draw the product card focus outline");
    good(view->input({.kind = ii::gui::WidgetInputKind::key_up, .key = ii::gui::WidgetKey::space}));

    const auto searchField = take(view->find("apps010-search"));
    press(searchField, 45); release(searchField, 45);
    check(take(searchField.snapshot()).focused && !outline(searchField),
          "pointer focus on the search field must not draw a keyboard focus outline");
    good(view->input({.kind = ii::gui::WidgetInputKind::text, .text = "Canvas"}));
    check(scope->backend_0.query.get() == "Canvas", "a pointer-focused search field must still accept text");
    good(view->input({.kind = ii::gui::WidgetInputKind::key_down, .key = ii::gui::WidgetKey::left}));
    check(outline(searchField), "keyboard interaction must draw the search field focus outline");
    (void)scope->backend_0.execute({.kind = AppsMainCommand::Kind::search, .text = ""});

    (void)scope->backend_0.execute({.kind = AppsMainCommand::Kind::resize, .width = 480, .height = 400});
    good(view->paint({480, 400}));
    check(scope->backend_0.compact.get(), "a narrow window must use the compact arrangement");
    const auto narrowSearch = take(take(view->find("apps010-toolbar-search")).snapshot());
    const auto narrowAvatar = take(take(view->find("apps010-toolbar-account")).snapshot());
    check(narrowSearch.bounds.x >= 86 && narrowAvatar.bounds.x + narrowAvatar.bounds.width <= 480,
          "the toolbar must fit between native window controls and the minimum window edge");
    check(take(take(view->find("apps010-compact-nav")).snapshot()).visible,
          "compact layout must preserve product navigation");
    good(take(view->find("apps010-compact-account")).activate());
    check(effects.back().kind == AppsMainEffect::Kind::account, "compact navigation must also open the account screen");
    good(view->close());
}
