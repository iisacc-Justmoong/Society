#include "AppsMain.generated.h"
#include <iiGUI>

#include <algorithm>
#include <cmath>
#include <memory>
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
    ii::gui::PaintCapabilities capabilities() const noexcept override { return {}; }
    ii::core::Result<void> begin_frame(const ii::gui::PaintFrameInfo &) override { images.clear(); return {}; }
    ii::core::Result<void> begin_scene(const ii::gui::PaintSceneInfo &) override { return {}; }
    ii::core::Result<void> end_scene() override { return {}; }
    ii::core::Result<void> begin_layer(const ii::gui::PaintLayerInfo &) override { return {}; }
    ii::core::Result<void> draw_panels(std::span<const ii::gui::Panel>) override { return {}; }
    ii::core::Result<void> draw_text(std::span<const ii::gui::TextRun>) override { return {}; }
    ii::core::Result<void> draw_images(std::span<const ii::gui::ImageRun> value) override {
        images.insert(images.end(), value.begin(), value.end()); return {};
    }
    ii::core::Result<void> end_layer() override { return {}; }
    ii::core::Result<void> present() override { return {}; }
    void abort_frame() noexcept override {}
};
/// Supplies inert vectors so this test never reads application resources.
struct Icons final : lvui::IconSource {
    lvui::IconResult<std::shared_ptr<const lvui::IconAsset>> resolve(std::string_view) const override {
        return image;
    }
    std::uint64_t revision() const noexcept override { return 1; }
    std::shared_ptr<const lvui::IconAsset> image =
        std::make_shared<const lvui::IconAsset>(lvui::IconAsset{R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="12" height="12"/>)svg"});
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
    std::vector<AppsMainEffect> effects;
    auto view = take(ii::gui::PaintView::create(device, [&](auto &builder) {
        return View::build(builder, {}, [&](auto &value) {
            auto &vm = value.backend_0;
            vm.iconSource = std::make_shared<Icons>();
            AppsMainCommand catalogue{.kind = AppsMainCommand::Kind::catalogue};
            catalogue.products = {{"dreamscapes", "Dreamscapes", "Images", "Available", "Install", "iisacc", false, true, image},
                                  {"congregation", "Congregation", "Canvas", "Installed", "Open", "iisacc", true, true, image}};
            (void)vm.execute(catalogue);
            vm.showAll = [&vm] { (void)vm.execute({.kind = AppsMainCommand::Kind::all}); };
            vm.showInstalled = [&vm] { (void)vm.execute({.kind = AppsMainCommand::Kind::installed}); };
            vm.searchChanged = [&vm](const std::string &text) { (void)vm.execute({.kind = AppsMainCommand::Kind::search, .text = text}); };
            vm.selectProduct = [&vm](const std::string &id) {
                return [&vm, id] { (void)vm.execute({.kind = AppsMainCommand::Kind::select, .text = id}); };
            };
            vm.primaryAction = [&vm, &effects] { effects.push_back(vm.execute({.kind = AppsMainCommand::Kind::primaryAction})); };
            vm.retryCatalogue = [] {};
        }, &scope);
    }, View::appearance()));
    (void)scope->backend_0.execute({.kind = AppsMainCommand::Kind::resize, .width = 1100, .height = 720});
    good(view->paint({1100, 720}));
    const auto heading = take(take(view->find("apps010-heading")).snapshot());
    const auto search = take(take(view->find("apps010-search")).snapshot());
    check(heading.bounds.y + heading.bounds.height <= search.bounds.y, "search must follow the heading without overlap");
    check(take(take(view->find("apps010-all")).snapshot()).visible, "All apps navigation must be available");
    const auto branch = take(view->find("@lvui/conditional/22"));
    const auto catalog = take(take(branch.content_item("catalog@2/apps010-catalog")).snapshot());
    const auto detail = take(take(branch.content_item("detail@3/apps010-detail")).snapshot());
    check(catalog.bounds.x + catalog.bounds.width <= detail.bounds.x, "catalogue and detail must not overlap");
    good(take(branch.content_item("detail@3/apps010-action")).activate());
    check(effects.size() == 1 && effects.back().kind == AppsMainEffect::Kind::install,
          "the displayed action must dispatch the selected product");
    (void)scope->backend_0.execute({.kind = AppsMainCommand::Kind::operation, .text = "Opening the system installer",
                                    .id = "dreamscapes", .phase = AppsInstallPhase::handingOff});
    check(take(take(branch.content_item("detail@3/apps010-status")).snapshot()).text == "Opening installer" &&
          !take(take(branch.content_item("detail@3/apps010-action")).snapshot()).visible,
          "the rendered handoff-in-progress state must prevent a duplicate install");
    (void)scope->backend_0.execute({.kind = AppsMainCommand::Kind::operation, .id = "dreamscapes", .phase = AppsInstallPhase::idle});
    const auto rows = take(branch.content_item("catalog@2/apps010-products"));
    good(take(rows.keyed_content_item("congregation", "catalog@2/apps010-select")).activate());
    check(scope->backend_0.selectedId.get() == "congregation", "activating a product card must select its own product");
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
    (void)scope->backend_0.execute({.kind = AppsMainCommand::Kind::resize, .width = 480, .height = 400});
    good(view->paint({480, 400}));
    check(scope->backend_0.compact.get(), "a narrow window must use the compact arrangement");
    check(take(take(view->find("apps010-compact-nav")).snapshot()).visible,
          "compact layout must preserve product navigation");
    good(view->close());
}
