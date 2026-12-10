#include "StorageMain.generated.h"
#include <iiGUI>
#include <iiGUI/CompiledViewSource.h>
#include <iiJson>
#include <memory>
#include <source_location>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
void check(bool condition, const char *message) { if (!condition) throw std::runtime_error(message); }
template<class T> T take(ii::core::Result<T> result, const std::source_location where=std::source_location::current()) {
    if (!result) throw std::runtime_error(result.error().message+" at line "+std::to_string(where.line()));
    return std::move(*result);
}
void good(ii::core::Result<void> result) { if (!result) throw std::runtime_error(result.error().message); }
struct Device final : ii::gui::PaintDevice {
    ii::gui::PaintCapabilities capabilities() const noexcept override {
        return {.api = ii::gui::GraphicsApi::vulkan, .hardware = true, .native_api = true,
                .backdrop = true, .shadow = true, .content_transform = true, .scene_sources = true};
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
    lvui::IconResult<std::shared_ptr<const lvui::IconAsset>> resolve(std::string_view) const override {
        return std::make_shared<const lvui::IconAsset>(lvui::IconAsset{R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="18" height="18"/>)svg"});
    }
    std::uint64_t revision() const noexcept override { return 1; }
};
}
int main() {
    using View=lvui_generated::StorageMain;
    ii::runtime::EventLoop events;
    ii::runtime::FrameLoop frames(events);
    std::shared_ptr<View::Scope> scope;
    std::vector<ii::core::Value> sent;
    std::string openedModel;
    const auto source=ii::gui::compiled_view_source([&](auto &builder) {
        return View::build(builder, {}, [&](auto &value) {
            auto &vm=value.backend_0;
            vm.storageIconSource=std::make_shared<Icons>();
            vm.setStorageSections({{"files","Files","Files","database"},{"photos","Photos","Photos","fileTypesimage"}, {"models","Models","Models","warehouse"}});
            vm.setModelCards({{"model-1","Example","Language","1 GB","",{{"Format","GGUF"}},true}},"");
            std::vector<NativeStorageCategory> categories;
            for (int index=0;index<23;++index) categories.push_back({"category-"+std::to_string(index),"Category "+std::to_string(index)});
            vm.setModelCategories(std::move(categories));
            vm.modelAction=[&](const std::string &id) {return [&,id] {openedModel=id;};};
            vm.storageSectionAction=[&vm](const std::string &id) { return [&vm,id] { vm.activateStorageSection(id); }; };
            vm.onRequest=[&](ii::core::Value request) { sent.push_back(std::move(request)); return true; };
            vm.resizeStorage(1100,664);
            const auto state=ii::json::parse(R"({"type":"state","state":{"selectedContainer":"/fixture/Society"}})");
            check(bool(state), "fixture state must parse"); vm.receive(*state);
        }, &scope);
    });
    std::optional<ii::gui::NativeView> embedded;
    auto view=take(ii::gui::PaintView::create(std::make_shared<Device>(), [&](auto &builder) -> ii::core::Result<void> {
        auto content=ii::gui::NativeView::create(builder, {}, "storage-native-host", {.source=source, .width=1100, .height=664});
        if (!content) return std::unexpected(content.error());
        embedded.emplace(std::move(*content));
        return {};
    }, {}, ii::gui::PaintViewServices{.events=&events, .frames=&frames}));
    good(view->paint({1100,664}));
    check(embedded.has_value(), "the Storage source must mount in an iiGUI NativeView");
    // Exercise a populated LVUI table so its filename cell composes the icon.
    const auto requestId=sent.back().find("id")->get().get<std::string>()->get();
    auto directory=ii::json::parse(R"({"path":"Files","generation":"g","revision":"r","status":"ready","count":1})");
    check(bool(directory),"directory fixture must parse");
    scope->backend_0.receive(ii::core::Value(ii::core::Value::Object{{"type",ii::core::Value("result")},
        {"id",ii::core::Value(requestId)},{"accepted",ii::core::Value(true)},{"directory",*directory}}));
    const auto pageId=sent.back().find("id")->get().get<std::string>()->get();
    auto rows=ii::json::parse(R"([{"name":"image.png","path":"Files/image.png","directory":false}])");
    check(bool(rows),"entry fixture must parse");
    scope->backend_0.receive(ii::core::Value(ii::core::Value::Object{{"type",ii::core::Value("result")},
        {"id",ii::core::Value(pageId)},{"accepted",ii::core::Value(true)},{"generation",ii::core::Value("g")},
        {"revision",ii::core::Value("r")},{"offset",ii::core::Value(0)},{"count",ii::core::Value(1)},{"entries",*rows}}));
    good(view->paint({1100,664}));
    const auto sidebar=take(take(embedded->content_item("storage-sidebar")).snapshot());
    check(sidebar.bounds.width==228, "the Storage sidebar uses the reference width");
    const auto sections=take(embedded->content_item("storage-sections"));
    good(take(sections.keyed_content_item("photos", "storage-section")).activate());
    check(scope->backend_0.path.get()=="Photos" && scope->backend_0.storageSections.get()[1].selected,
          "activating a rendered section selects its supplied storage directory");
    check(sent.size()==3, "navigation sends one new request through the existing Files boundary");
    good(take(sections.keyed_content_item("models", "storage-section")).activate());
    good(view->paint({1100,664}));
    check(scope->backend_0.modelsOverview.get(), "model navigation must activate the model overview");
    auto failures=take(scope->binding_diagnostics->failures());
    if (!failures.empty()) throw std::runtime_error("model view binding: "+failures.front().failure.error.message);
    // Conditional branches are separate iiGUI content scopes. Resolve each
    // active branch before looking up the virtual collection it owns.
    const auto remoteBranch=take(embedded->content_item("@lvui/conditional/26"));
    const auto photoBranch=take(remoteBranch.content_item("@lvui/conditional/39"));
    const auto modelBranch=take(photoBranch.content_item("@lvui/conditional/43"));
    const auto cards=take(modelBranch.content_item("storage-model-cards"));
    good(take(cards.keyed_content_item("model-1", "storage-model-card.surface")).activate());
    check(openedModel=="model-1", "the rendered LVUI model card activates its supplied catalog identity");
    good(take(cards.keyed_content_item("model-1", "storage-model-card.menu")).activate());
    check(scope->backend_0.modelMenuOpen.get(), "the rendered model card opens its actions");
    good(view->paint({1100,664}));
    failures=take(scope->binding_diagnostics->failures());
    if (!failures.empty()) throw std::runtime_error("model actions binding: "+failures.front().failure.error.message);
    scope->backend_0.closeModelMenu();
    good(take(sections.keyed_content_item("photos", "storage-section")).activate());
    const auto current=scope;
    good(embedded->root().set_visible(false));
    good(embedded->root().set_visible(true));
    good(embedded->set_options({.source=source, .width=900, .height=600}));
    check(scope==current && scope->backend_0.path.get()=="Photos", "hiding or resizing preserves the mounted Storage state");
    check(!embedded->content_item("storage-ribbon"), "the Storage view must not mount a ribbon");
    good(view->close());
}
