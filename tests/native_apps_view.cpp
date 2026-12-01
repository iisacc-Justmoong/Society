#include "NativeApps.generated.h"
#include <iiGUI>
#include <algorithm>
#include <memory>
#include <source_location>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {
void check(bool value, const char *message) { if (!value) throw std::runtime_error(message); }
template<class T> T take(ii::core::Result<T> result, const std::source_location location = std::source_location::current()) {
    if (!result) throw std::runtime_error(std::to_string(location.line()) + ": " + result.error().message);
    return std::move(*result);
}
void good(ii::core::Result<void> result) { if (!result) throw std::runtime_error(result.error().message); }
struct Device final : ii::gui::PaintDevice {
    std::vector<ii::gui::ImageRun> images;
    ii::gui::PaintCapabilities capabilities() const noexcept override { return {}; }
    ii::core::Result<void> begin_frame(const ii::gui::PaintFrameInfo &) override { images.clear(); return {}; }
    ii::core::Result<void> begin_scene(const ii::gui::PaintSceneInfo &) override { return {}; }
    ii::core::Result<void> end_scene() override { return {}; }
    ii::core::Result<void> begin_layer(const ii::gui::PaintLayerInfo &) override { return {}; }
    ii::core::Result<void> draw_panels(std::span<const ii::gui::Panel>) override { return {}; }
    ii::core::Result<void> draw_text(std::span<const ii::gui::TextRun>) override { return {}; }
    ii::core::Result<void> draw_images(std::span<const ii::gui::ImageRun> runs) override { images.insert(images.end(), runs.begin(), runs.end()); return {}; }
    ii::core::Result<void> end_layer() override { return {}; }
    ii::core::Result<void> present() override { return {}; }
    void abort_frame() noexcept override {}
};
struct Icons final : lvui::IconSource {
    lvui::IconResult<std::shared_ptr<const lvui::IconAsset>> resolve(std::string_view) const override { return image; }
    std::uint64_t revision() const noexcept override { return 1; }
    std::shared_ptr<const lvui::IconAsset> image = std::make_shared<const lvui::IconAsset>(lvui::IconAsset{R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="18" height="18"/>)svg"});
};
}

int main() {
    using View = lvui_generated::NativeApps;
    const auto artwork = take(ii::gui::rgba_image(2, 2, std::vector<std::uint8_t>(16, 255)));
    const auto device = std::make_shared<Device>();
    std::shared_ptr<View::Scope> scope;
    std::vector<std::string> actions;
    auto view = take(ii::gui::PaintView::create(device, [&](auto &builder) {
        return View::build(builder, {}, [&](auto &value) {
            value.backend_0.iconSource = std::make_shared<Icons>();
            value.backend_0.setApps({{"congregation", "Congregation", "Canvas", "Not installed", "Install", "iisacc", false, true, artwork},
                                     {"dreamscapes", "Dreamscapes", "Images", "Installed", "Open", "iisacc", true, true, artwork}});
            value.backend_0.onAction = [&](const std::string &id) { actions.push_back(id); };
        }, &scope);
    }, View::appearance()));
    scope->backend_0.resize(1440, 844);
    good(view->paint({1440, 844}));
    const auto sidebar = take(take(view->find("apps-sidebar")).snapshot());
    check(sidebar.bounds.width == 220, "Apps uses the Figma sidebar width");
    const auto heading = take(take(view->find("apps-heading")).snapshot());
    const auto search = take(take(view->find("apps-search")).snapshot());
    const auto catalog = take(take(view->find("apps-catalog")).snapshot());
    const auto detail = take(take(view->find("apps-detail")).snapshot());
    const auto cardsViewport = take(take(view->find("apps-cards-scroll")).snapshot());
    const auto activity = take(take(view->find("apps-activity")).snapshot());
    check(heading.bounds.y + heading.bounds.height <= search.bounds.y, "the search field must follow the page heading without overlap");
    check(search.bounds.y + search.bounds.height <= cardsViewport.bounds.y, "the app cards must follow the search field without overlap");
    check(cardsViewport.bounds.y + cardsViewport.bounds.height <= activity.bounds.y, "installation activity must follow the card viewport without overlap");
    check(catalog.bounds.x + catalog.bounds.width <= detail.bounds.x, "the selected app details must not overlap the catalogue");
    const auto detailIcon = take(take(view->find("apps-detail-icon")).snapshot());
    check(detailIcon.bounds.width == 48 && detailIcon.bounds.height == 48, "the selected-app icon uses the Figma slot");
    const auto rows = take(view->find("apps-rows"));
    const auto cards = take(rows.keyed_content_item("congregation", "apps-cards"));
    const auto firstCard = take(cards.keyed_content_item("congregation"));
    const auto accessibleCard = take(firstCard.content_item("apps-card-select"));
    check(!take(accessibleCard.snapshot()).selected, "the card must not draw a second selection inside its selected background");
    good(accessibleCard.activate());
    check(scope->backend_0.selectedId.get() == "congregation", "the card title remains keyboard and accessibility actionable");
    const auto cardIcon = take(take(firstCard.content_item("apps-card-icon")).snapshot());
    check(cardIcon.bounds.width == 64 && cardIcon.bounds.height == 64, "app cards use the Figma icon slot");
    check(take(take(firstCard.content_item("apps-card-artwork")).snapshot()).visible,
          "provided app artwork remains visible in the Figma icon slot");
    check(std::any_of(device->images.begin(), device->images.end(), [](const auto &run) {
        return run.bounds.width == 64 && run.bounds.height == 64 && run.radius == 12;
    }), "app artwork is clipped to the Figma corner radius");
    check(take(view->find("apps-detail-action")).snapshot().has_value(), "the selected app has an action in the detail panel");
    good(take(view->find("apps-detail-action")).activate());
    check(actions == std::vector<std::string>{"congregation"}, "detail action uses the selected app");
    const auto secondCardContent = take(cards.keyed_content_item("dreamscapes"));
    const auto secondCard = take(take(secondCardContent.content_item("apps-card-hit")).snapshot());
    const double x = secondCard.bounds.x + 8, y = secondCard.bounds.y + 8;
    good(view->input({.kind=ii::gui::WidgetInputKind::pointer_down,.x=x,.y=y,.buttons=1}));
    good(view->input({.kind=ii::gui::WidgetInputKind::pointer_up,.x=x,.y=y}));
    check(scope->backend_0.selectedId.get() == "dreamscapes", "clicking the card background selects its app");
    good(take(view->find("apps-mine")).activate());
    check(scope->backend_0.visibleApps.get().size() == 1 && scope->backend_0.selectedId.get() == "dreamscapes", "the rendered My apps navigation filters by installation");
    good(view->paint({1440, 844}));
    good(take(view->find("apps-detail-action")).activate());
    check(actions.back() == "dreamscapes", "detail action follows the current selection");
    scope->backend_0.setWebApps({{"web:portfolio", "Portfolio", "Creative work", "Web app", "Open web", "iisacc", false, true, artwork}}, true);
    good(take(view->find("apps-web")).activate());
    good(view->paint({1440, 844}));
    check(scope->backend_0.heading.get() == "Web apps" && !scope->backend_0.showDetail.get(),
          "the web catalogue uses the full content width without native details");
    check(take(take(view->find("apps-count")).snapshot()).text == "Web apps · 1", "the web catalogue count follows its provider");
    const auto webRows = take(view->find("apps-rows"));
    const auto webCards = take(webRows.keyed_content_item("web:portfolio", "apps-cards"));
    const auto webCard = take(webCards.keyed_content_item("web:portfolio"));
    good(take(webCard.content_item("apps-web-select")).activate());
    check(scope->backend_0.showDetail.get() && scope->backend_0.detailName.get() == "Portfolio",
          "the web card exposes its details through keyboard and accessibility activation");
    good(view->paint({1440, 844}));
    check(!take(take(view->find("apps-uninstall")).snapshot()).visible, "web details do not offer native uninstall");
    good(take(view->find("apps-detail-close")).activate());
    check(!scope->backend_0.showDetail.get(), "closing web details restores the web catalogue");
    good(take(view->find("apps-extensions")).activate());
    good(view->paint({1440, 844}));
    check(take(take(view->find("apps-empty-title")).snapshot()).text == "No extensions to show", "extensions show their own empty state");
    good(take(view->find("apps-elements")).activate());
    good(view->paint({1440, 844}));
    check(take(take(view->find("apps-empty-title")).snapshot()).text == "No elements to show", "elements show their own empty state");
    good(take(view->find("apps-all")).activate());
    good(view->paint({1440, 844}));
    const auto searchField = take(take(view->find("apps-search")).snapshot());
    const double searchX = searchField.bounds.x + 60, searchY = searchField.bounds.y + searchField.bounds.height / 2;
    good(view->input({.kind=ii::gui::WidgetInputKind::pointer_down,.x=searchX,.y=searchY,.buttons=1}));
    good(view->input({.kind=ii::gui::WidgetInputKind::pointer_up,.x=searchX,.y=searchY}));
    good(view->input({.kind=ii::gui::WidgetInputKind::text,.text="Dream"}));
    check(scope->backend_0.query.get() == "Dream" && scope->backend_0.visibleApps.get().size() == 1,
          "editing the visible search field filters the active collection");
    scope->backend_0.resize(480, 320);
    good(view->paint({480, 320}));
    check(take(take(view->find("apps-compact-nav")).snapshot()).visible, "narrow layouts retain collection navigation");
    const auto mainScroll = take(take(view->find("apps-content-scroll")).snapshot());
    check(mainScroll.bounds.height <= 320, "short layouts keep the main content in a scrollable viewport");
    good(view->close());
}
