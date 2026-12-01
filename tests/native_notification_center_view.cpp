#include "NativeNotificationCenter.generated.h"
#include <iiGUI>
#include <memory>
#include <source_location>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
void check(bool value, const char *message) { if (!value) throw std::runtime_error(message); }
template<class T> T take(ii::core::Result<T> result, const std::source_location where = std::source_location::current()) {
    if (!result) {
        std::string message = result.error().message;
        if (result.error().cause) try { std::rethrow_exception(result.error().cause); }
        catch (const std::exception &cause) { message += ": "; message += cause.what(); }
        throw std::runtime_error(std::to_string(where.line()) + ": " + message);
    }
    return std::move(*result);
}
void good(ii::core::Result<void> result) { if (!result) throw std::runtime_error(result.error().message); }

/// A headless paint sink: layout and input come from iiGUI, not a platform window.
struct Device final : ii::gui::PaintDevice {
    ii::gui::PaintCapabilities capabilities() const noexcept override {
        return {.backdrop = true, .shadow = true, .content_transform = true};
    }
    ii::core::Result<void> begin_frame(const ii::gui::PaintFrameInfo &) override { return {}; }
    ii::core::Result<void> begin_scene(const ii::gui::PaintSceneInfo &) override { return {}; }
    ii::core::Result<void> end_scene() override { return {}; }
    ii::core::Result<void> begin_layer(const ii::gui::PaintLayerInfo &) override { return {}; }
    ii::core::Result<void> draw_panels(std::span<const ii::gui::Panel>) override { return {}; }
    ii::core::Result<void> draw_text(std::span<const ii::gui::TextRun>) override { return {}; }
    ii::core::Result<void> draw_images(std::span<const ii::gui::ImageRun>) override { return {}; }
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
    using View = lvui_generated::NativeNotificationCenter;
    std::shared_ptr<View::Scope> scope;
    const auto device = std::make_shared<Device>();
    auto view = take(ii::gui::PaintView::create(device, [&](auto &builder) {
        return View::build(builder, {}, [&](auto &value) {
            auto &vm = value.backend_0;
            vm.iconSource = std::make_shared<Icons>();
            vm.title.set("Notification fixture"); vm.clearLabel.set("Clear fixture"); vm.emptyLabel.set("No fixture entries.");
            vm.popupWidth.set(420); vm.popupHeight.set(480);
            vm.contentWidth.set(396); vm.contentHeight.set(456);
            vm.clear = [&vm] { vm.entries.set({}); vm.hasEntries.set(false); };
            vm.dismiss = [&vm](const std::string &) { return [&vm] { vm.entries.set({}); vm.hasEntries.set(false); }; };
        }, &scope);
    }, View::appearance()));
    auto popup = take(view->find("notification-popover"));
    auto &vm = scope->backend_0;
    vm.entries.set({{"before-open", "Models", "Warning before open", "Dismiss notification: Warning before open"}});
    vm.hasEntries.set(true);
    good(popup.open_at(8, 8));
    good(view->paint({640, 600}));
    const auto initialRows = take(popup.popup_content("notification-rows"));
    const auto initialDismiss = take(initialRows.keyed_content_item("before-open", "notification-dismiss"));
    check(take(initialDismiss.snapshot()).bounds.width > 0, "entries recorded before opening must be laid out");
    good(take(popup.popup_content("notification-clear")).activate());
    good(view->paint({640, 600}));
    const auto checkEmpty = [&] {
        const auto title = take(take(popup.popup_content("notification-title")).snapshot());
        const auto empty = take(take(popup.popup_content("notification-empty")).snapshot());
        check(title.text == "Notification fixture" && empty.text == "No fixture entries.",
              "visible copy must come from the injected view model");
        check(empty.visible && empty.bounds.y >= title.bounds.y + title.bounds.height,
              "empty-state message must follow the header");
        check(empty.bounds.y - (title.bounds.y + title.bounds.height) < 40,
              "empty-state message must remain near the header");
        check(!take(take(popup.popup_content("notification-clear")).snapshot()).visible,
              "clear action must be hidden while empty");
    };
    checkEmpty();
    vm.entries.set({{"first", "Models", "First warning", "Dismiss notification: First warning"}});
    vm.hasEntries.set(true);
    good(view->paint({640, 600}));
    check(take(take(popup.popup_content("notification-clear")).snapshot()).visible,
          "clear action must appear for a populated list");
    good(take(popup.popup_content("notification-clear")).activate());
    good(view->paint({640, 600}));
    check(take(popup.snapshot()).opened, "clearing must not close the popover");
    checkEmpty();
    vm.entries.set({{"second", "Storage", "Second warning", "Dismiss notification: Second warning"}});
    vm.hasEntries.set(true);
    good(view->paint({640, 600}));
    const auto rows = take(popup.popup_content("notification-rows"));
    good(take(rows.keyed_content_item("second", "notification-dismiss")).activate());
    good(view->paint({640, 600}));
    checkEmpty();
    std::vector<NativeNotificationEntry> many;
    for (int i = 0; i < 1000; ++i) {
        const auto id = std::to_string(i);
        many.push_back({id, "Models", "Warning " + id, "Dismiss notification: Warning " + id});
    }
    vm.entries.set(std::move(many)); vm.hasEntries.set(true);
    good(view->paint({640, 600}));
    const auto manyRows = take(popup.popup_content("notification-rows"));
    const auto mounted = take(manyRows.keyed_content_keys());
    check(!mounted.empty() && mounted.size() < 1000,
          "a long notification history must mount only the visible rows");
    check(take(scope->binding_failures()).empty(), "a large history must not exhaust the widget budget");
    const auto viewport = take(popup.popup_content("notification-rows/viewport"));
    const auto scroll = take(viewport.snapshot());
    check(scroll.content_height > scroll.bounds.height, "a long history must remain scrollable");
    vm.revealKey.set("999"); vm.revealRevision.set(1);
    good(view->paint({640, 600}));
    check(take(take(manyRows.keyed_content_item("999", "notification-message")).snapshot()).text == "Warning 999",
          "a reveal request must mount the requested offscreen entry");
    good(viewport.set_scroll_offset(0));
    good(view->paint({640, 600}));
    good(viewport.set_scroll_offset(scroll.content_height));
    good(view->paint({640, 600}));
    const auto last = take(manyRows.keyed_content_item("999", "notification-message"));
    check(take(last.snapshot()).text == "Warning 999", "scrolling must expose the final entry");
    good(view->close());
}
