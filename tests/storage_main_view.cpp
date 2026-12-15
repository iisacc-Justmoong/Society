#include "StorageMain.generated.h"
#include "Society/Native/NativeBackendWire.h"
#include <iiGUI>
#include <iiGUI/CompiledViewSource.h>
#include <iiJson>
#include <cmath>
#include <memory>
#include <optional>
#include <source_location>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
void check(bool condition, const char *message) { if (!condition) throw std::runtime_error(message); }
// Fixture input follows the same explicit JSON-to-protocol boundary as the
// real backend. A malformed fixture remains a failed test, not an empty value.
std::optional<ii::core::Value> fixtureValue(std::string_view input) {
    const auto value = ii::json::parse(input);
    if (!value) return std::nullopt;
    return society::native::detail::protocolValue<ii::core::Value>(*value);
}
template<class T> T take(ii::core::Result<T> result, const std::source_location where=std::source_location::current()) {
    if (!result) {
        if (result.error().cause) std::rethrow_exception(result.error().cause);
        throw std::runtime_error(result.error().message+" at line "+std::to_string(where.line()));
    }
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
            vm.onRestoreGridSelection=[&navigation=value.backend_1](const auto &keys) {
                navigation.configure({.mode=lvui::native::CollectionSelectionMode::multiple});
                const auto current=keys.empty() ? std::string{} : keys.back();
                (void)navigation.set_state({.current_key=current,.anchor_key=current,.selected_keys=keys});
            };
            vm.storageIconSource=std::make_shared<Icons>();
            vm.setStorageSections({{"files","Files","Files","database"},{"photos","Photos","Photos","fileTypesimage"},
                {"models","Models","Models","warehouse"},{"history","Generation History","Generation History","profileCPU"}});
            vm.setModelCards({{"model-1","Example","Language","1 GB","",{{"Format","GGUF"}},true}},"");
            std::vector<NativeStorageCategory> categories;
            for (int index=0;index<23;++index) categories.push_back({"category-"+std::to_string(index),"Category "+std::to_string(index)});
            vm.setModelCategories(std::move(categories));
            vm.modelAction=[&](const std::string &id) {return [&,id] {openedModel=id;};};
            vm.storageSectionAction=[&vm](const std::string &id) { return [&vm,id] { vm.activateStorageSection(id); }; };
            vm.onRequest=[&](ii::core::Value request) { sent.push_back(std::move(request)); return true; };
            vm.resizeStorage(1100,664);
            const auto state=fixtureValue(R"({"type":"state","state":{"selectedContainer":"/fixture/Society"}})");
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
    auto directory=fixtureValue(R"({"path":"Files","generation":"g","revision":"r","status":"ready","count":1})");
    check(bool(directory),"directory fixture must parse");
    scope->backend_0.receive(ii::core::Value(ii::core::Value::Object{{"type",ii::core::Value("result")},
        {"id",ii::core::Value(requestId)},{"accepted",ii::core::Value(true)},{"directory",*directory}}));
    const auto pageId=sent.back().find("id")->get().get<std::string>()->get();
    auto rows=fixtureValue(R"([{"name":"image.png","path":"Files/image.png","directory":false,"size":"1024","resident":true}])");
    check(bool(rows),"entry fixture must parse");
    scope->backend_0.receive(ii::core::Value(ii::core::Value::Object{{"type",ii::core::Value("result")},
        {"id",ii::core::Value(pageId)},{"accepted",ii::core::Value(true)},{"generation",ii::core::Value("g")},
        {"revision",ii::core::Value("r")},{"offset",ii::core::Value(0)},{"count",ii::core::Value(1)},{"entries",*rows}}));
    good(view->paint({1100,664}));
    const auto sidebar=take(take(embedded->content_item("storage-sidebar")).snapshot());
    check(sidebar.bounds.width==228, "the Storage sidebar uses the reference width");
    auto &files=scope->backend_0;
    const auto ribbon=take(take(embedded->content_item("storage-ribbon")).snapshot());
    const auto content=take(take(embedded->content_item("storage-content")).snapshot());
    check(ribbon.visible && ribbon.bounds.height==159 && content.bounds.y>=ribbon.bounds.y+ribbon.bounds.height,
          "the original ribbon spans the area above Files and its inspector");
    good(take(embedded->content_item("storage-ribbon-view")).activate());
    check(files.ribbonTabIndex.get()==2 && files.ribbonGroups.get().front().label=="Layout",
          "the rendered View tab selects the matching command groups");
    good(take(embedded->content_item("storage-ribbon-search-tab")).activate());
    check(files.ribbonTabIndex.get()==5 && files.ribbonSearchActive.get(),
          "the rendered Search tab selects the shared search controls");
    good(take(embedded->content_item("storage-ribbon-home")).activate());
    const auto ribbonAction=[&](const std::string &id) {
        const auto groups=take(embedded->content_item("storage-ribbon-group-list"));
        const auto actions=take(groups.keyed_content_item("select","storage-ribbon-actions"));
        return take(actions.keyed_content_item(id,"storage-ribbon-action"));
    };
    good(ribbonAction("select-all").activate());
    check(files.inspectorTitle.get()=="image.png", "the rendered Select all command selects the current page");
    good(ribbonAction("clear").activate());
    check(!files.inspectorVisible.get(), "the rendered Clear command clears the selected page");
    const auto filesRemoteBranch=take(embedded->content_item("@lvui/conditional/76"));
    const auto filesPhotoBranch=take(filesRemoteBranch.content_item("@lvui/conditional/89"));
    const auto filesModelBranch=take(filesPhotoBranch.content_item("@lvui/conditional/93"));
    const auto filesGridBranch=take(filesModelBranch.content_item("@lvui/conditional/105"));
    const auto table=take(take(filesGridBranch.content_item("storage-table")).snapshot());
    std::string openedFile;
    files.onOpenFile=[&](const auto &path)->std::optional<std::string>{openedFile=path;return {};};
    const auto pressRow=[&](std::uint32_t count,double timestamp) {
        ii::gui::WidgetInput down{.kind=ii::gui::WidgetInputKind::pointer_down,
            .x=table.bounds.x+40,.y=table.bounds.y+34,.timestamp=timestamp,.buttons=1,.native_click_count=count};
        good(view->input(down)); auto up=down; up.kind=ii::gui::WidgetInputKind::pointer_up; good(view->input(up));
    };
    pressRow(1,1.0); pressRow(2,1.2);
    check(sent.back().find("op")->get().get<std::string>()->get()=="directoryActivate",
          "double-clicking the rendered file row asks the daemon to open it");
    const auto activationId=sent.back().find("id")->get().get<std::string>()->get();
    files.receive(ii::core::Value(ii::core::Value::Object{{"type",ii::core::Value("directoryActivated")},
        {"id",ii::core::Value(activationId)},{"generation",ii::core::Value("g")},
        {"relative",ii::core::Value("Files/image.png")},{"path",ii::core::Value("/fixture/Society/Files/image.png")},
        {"error",ii::core::Value("")}}));
    check(openedFile=="/fixture/Society/Files/image.png", "the activated row opens only the daemon-prepared file");
    files.onRevealFile=[](const std::string &)->std::optional<std::string>{return {};};
    files.selected(lvui::TableSelection{{"Files/image.png","name"},{"Files/image.png","name"}});
    files.resizeStorage(1440,844);
    good(embedded->set_options({.source=source, .width=1440, .height=844}));
    good(view->paint({1440,844}));
    const auto toolbar=take(take(embedded->content_item("storage-files-toolbar")).snapshot());
    const auto search=take(take(embedded->content_item("storage-files-search")).snapshot());
    const auto inspector=take(take(embedded->content_item("storage-inspector")).snapshot());
    check(toolbar.bounds.width==844 && search.bounds.width==205 && inspector.bounds.width==320,
          "wide Files renders the original controls and inspector proportions");
    check(files.inspectorSingle.get() && files.inspectorDisplaySize.get()=="1.0 KB" && files.inspectorRevealAction.get().enabled,
          "the selected resource displays supplied metadata and an available reveal action");
    good(take(embedded->content_item("storage-grid-mode")).activate());
    check(files.gridActive.get() && files.inspectorTitle.get()=="image.png" &&
          scope->backend_1.is_selected(files.gridRows.get().front().id),
          "the Grid control preserves the selected file in the actual collection navigator");
    good(view->paint({1440,844}));
    const auto grid=take(filesGridBranch.content_item("storage-grid"));
    const auto gridTile=take(take(grid.keyed_content_item(files.gridRows.get().front().id)).snapshot());
    const auto beforeGridActivation=sent.size();
    const auto pressGrid=[&](std::uint32_t count,double timestamp) {
        ii::gui::WidgetInput down{.kind=ii::gui::WidgetInputKind::pointer_down,
            .x=gridTile.bounds.x+10,.y=gridTile.bounds.y+10,.timestamp=timestamp,.buttons=1,.native_click_count=count};
        good(view->input(down)); auto up=down; up.kind=ii::gui::WidgetInputKind::pointer_up; good(view->input(up));
    };
    pressGrid(1,1.6);
    good(view->input({.kind=ii::gui::WidgetInputKind::key_down,.key=ii::gui::WidgetKey::space}));
    check(files.previewOpen.get() && scope->backend_1.is_selected(files.gridRows.get().front().id),
          "Space opens the grid preview without toggling selection");
    good(view->input({.kind=ii::gui::WidgetInputKind::key_down,.key=ii::gui::WidgetKey::space}));
    good(view->input({.kind=ii::gui::WidgetInputKind::key_up,.key=ii::gui::WidgetKey::space}));
    check(!files.previewOpen.get(),"Space closes the quick preview");
    pressGrid(1,2.0); pressGrid(2,2.2);
    check(sent.size()==beforeGridActivation+1 && sent.back().find("op") &&
          sent.back().find("op")->get().get<std::string>()->get()=="directoryActivate",
          "double-clicking the rendered grid tile activates the selected file");
    good(take(embedded->content_item("storage-list-mode")).activate());
    const auto selection=files.controller.get()->selected_rows();
    check(!files.gridActive.get() && selection && *selection==std::vector<std::string>{"Files/image.png"} &&
          files.inspectorTitle.get()=="image.png", "the List control restores the same selected row and inspector");
    good(view->paint({1440,844}));
    const auto listBounds=take(take(filesGridBranch.content_item("storage-table")).snapshot()).bounds;
    ii::gui::WidgetInput rowDown{.kind=ii::gui::WidgetInputKind::pointer_down,
        .x=listBounds.x+40,.y=listBounds.y+34,.timestamp=3.0,.buttons=1,.native_click_count=1};
    good(view->input(rowDown)); auto rowUp=rowDown; rowUp.kind=ii::gui::WidgetInputKind::pointer_up; good(view->input(rowUp));
    good(view->input({.kind=ii::gui::WidgetInputKind::key_down,.key=ii::gui::WidgetKey::space}));
    check(files.previewOpen.get(),"Space opens the preview from the rendered table");
    files.closePreview();
    good(take(embedded->content_item("storage-grid-mode")).activate());
    files.sortDate();
    const auto sortedOpen=sent.back().find("id")->get().get<std::string>()->get();
    const auto sortedDirectory=fixtureValue(R"({"path":"Files","generation":"g2","revision":"r2","status":"ready","count":1})");
    check(bool(sortedDirectory),"sorted directory fixture must parse");
    files.receive(ii::core::Value(ii::core::Value::Object{{"type",ii::core::Value("result")},{"id",ii::core::Value(sortedOpen)},
        {"accepted",ii::core::Value(true)},{"directory",*sortedDirectory}}));
    const auto sortedPage=sent.back().find("id")->get().get<std::string>()->get();
    files.receive(ii::core::Value(ii::core::Value::Object{{"type",ii::core::Value("result")},{"id",ii::core::Value(sortedPage)},
        {"accepted",ii::core::Value(true)},{"generation",ii::core::Value("g2")},{"revision",ii::core::Value("r2")},
        {"offset",ii::core::Value(0)},{"count",ii::core::Value(1)},{"entries",*rows}}));
    check(files.inspectorTitle.get()=="image.png" && scope->backend_1.is_selected(files.gridRows.get().front().id),
          "sorting restores the selected file and the new key in the live grid navigator");
    good(take(embedded->content_item("storage-list-mode")).activate());
    files.sortName();
    const auto listOpen=sent.back().find("id")->get().get<std::string>()->get();
    const auto listDirectory=fixtureValue(R"({"path":"Files","generation":"g3","revision":"r3","status":"ready","count":1})");
    check(bool(listDirectory),"sorted table fixture must parse");
    files.receive(ii::core::Value(ii::core::Value::Object{{"type",ii::core::Value("result")},{"id",ii::core::Value(listOpen)},
        {"accepted",ii::core::Value(true)},{"directory",*listDirectory}}));
    const auto listPage=sent.back().find("id")->get().get<std::string>()->get();
    files.receive(ii::core::Value(ii::core::Value::Object{{"type",ii::core::Value("result")},{"id",ii::core::Value(listPage)},
        {"accepted",ii::core::Value(true)},{"generation",ii::core::Value("g3")},{"revision",ii::core::Value("r3")},
        {"offset",ii::core::Value(0)},{"count",ii::core::Value(1)},{"entries",*rows}}));
    good(view->paint({1440,844}));
    good(take(filesGridBranch.content_item("storage-table.body")).focus());
    const auto beforeListActivation=sent.size();
    good(view->input({.kind=ii::gui::WidgetInputKind::key_down,.key=ii::gui::WidgetKey::enter}));
    check(sent.size()==beforeListActivation+1 && sent.back().find("op") &&
          sent.back().find("op")->get().get<std::string>()->get()=="directoryActivate",
          "Enter activates the selected table row restored after sorting");
    files.onSortMenu=[&] {
        const auto anchor=take(embedded->content_item("storage-sort"));
        const auto menu=take(embedded->content_item("storage-sort-menu"));
        good(menu.open_for(anchor,0,22));
    };
    good(take(embedded->content_item("storage-sort")).activate());
    check(take(take(embedded->content_item("storage-sort-menu")).snapshot()).opened,
          "the Sort button opens the LVUI menu at its anchor");
    good(take(embedded->content_item("storage-sort-size")).activate());
    check(sent.back().find("sort")->get().get<std::string>()->get()=="size",
          "the Sort menu forwards the selected field to the existing directory service");
    const auto largeOpen=sent.back().find("id")->get().get<std::string>()->get();
    const auto largeDirectory=fixtureValue(R"({"path":"Files","generation":"large","revision":"large-r","status":"ready","count":130})");
    check(bool(largeDirectory),"large directory fixture must parse");
    files.receive(ii::core::Value(ii::core::Value::Object{{"type",ii::core::Value("result")},{"id",ii::core::Value(largeOpen)},
        {"accepted",ii::core::Value(true)},{"directory",*largeDirectory}}));
    for (const auto [offset,count]:std::vector<std::pair<int,int>>{{0,64},{64,64},{128,2}}) {
        const auto page=sent.back().find("id")->get().get<std::string>()->get();
        ii::core::Value::Array entries;
        for (int index=offset;index<offset+count;++index) {
            const auto name="file-"+std::to_string(index)+(index==129?".png":".txt");
            entries.emplace_back(ii::core::Value::Object{{"name",ii::core::Value(name)},
                {"path",ii::core::Value("Files/"+name)},{"directory",ii::core::Value(false)},
                {"suffix",ii::core::Value(index==129?"png":"txt")}});
        }
        files.receive(ii::core::Value(ii::core::Value::Object{{"type",ii::core::Value("result")},{"id",ii::core::Value(page)},
            {"accepted",ii::core::Value(true)},{"generation",ii::core::Value("large")},{"revision",ii::core::Value("large-r")},
            {"offset",ii::core::Value(offset)},{"count",ii::core::Value(130)},{"entries",ii::core::Value(std::move(entries))}}));
    }
    good(view->paint({1440,844}));
    good(take(filesGridBranch.content_item("storage-table.body")).focus());
    good(view->input({.kind=ii::gui::WidgetInputKind::key_down,.key=ii::gui::WidgetKey::end}));
    check(files.inspectorTitle.get()=="file-129.png" && !files.canNext.get(),
          "the rendered table navigates continuously beyond the first daemon page");
    good(view->input({.kind=ii::gui::WidgetInputKind::key_down,.key=ii::gui::WidgetKey::enter}));
    check(sent.back().find("path") && sent.back().find("path")->get().get<std::string>()->get()=="Files/file-129.png",
          "the last visible row activates its actual file path");
    files.onThumbnails=[](auto) {};
    good(take(embedded->content_item("storage-grid-mode")).activate());
    good(view->paint({1440,844}));
    const auto largeGrid=take(filesGridBranch.content_item("storage-grid"));
    const auto lastKey=files.gridRows.get().back().id;
    check(scope->backend_1.is_selected(lastKey) && largeGrid.keyed_content_item(lastKey).has_value(),
          "the grid reveals the selected item from the later daemon page");
    const auto *visiblePaths=sent.back().find("paths") ? &sent.back().find("paths")->get() : nullptr;
    check(sent.back().find("op") && sent.back().find("op")->get().get<std::string>()->get()=="directoryResolve" &&
          visiblePaths && visiblePaths->get<ii::core::Value::Array>() &&
          visiblePaths->get<ii::core::Value::Array>()->get().size()==1 &&
          visiblePaths->get<ii::core::Value::Array>()->get().front().get<std::string>()->get()=="Files/file-129.png",
          "the generated grid requests the visible image from the later daemon page");
    const auto beforePhotos=sent.size();
    const auto sections=take(embedded->content_item("storage-sections"));
    good(take(sections.keyed_content_item("photos", "storage-section")).activate());
    check(scope->backend_0.path.get()=="Photos" && scope->backend_0.storageSections.get()[1].selected,
          "activating a rendered section selects its supplied storage directory");
    check(sent.size()==beforePhotos+1, "navigation sends one new request through the existing Files boundary");
    good(take(sections.keyed_content_item("models", "storage-section")).activate());
    good(view->paint({1100,664}));
    check(scope->backend_0.modelsOverview.get(), "model navigation must activate the model overview");
    auto failures=take(scope->binding_diagnostics->failures());
    if (!failures.empty()) throw std::runtime_error("model view binding: "+failures.front().failure.error.message);
    // Conditional branches are separate iiGUI content scopes. Resolve each
    // active branch before looking up the virtual collection it owns.
    const auto remoteBranch=take(embedded->content_item("@lvui/conditional/76"));
    const auto photoBranch=take(remoteBranch.content_item("@lvui/conditional/89"));
    const auto modelBranch=take(photoBranch.content_item("@lvui/conditional/93"));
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
    check(!take(take(embedded->content_item("storage-ribbon")).snapshot()).visible,
          "the Files ribbon is hidden in the Photos section");
    files.onThumbnails={};
    files.resizeStorage(1100,664);
    good(embedded->set_options({.source=source, .width=1100, .height=664}));
    good(take(sections.keyed_content_item("history", "storage-section")).activate());
    const auto historyOpen=sent.back().find("id")->get().get<std::string>()->get();
    const auto historyDirectory=fixtureValue(R"({"path":"Generation History","generation":"history","revision":"history-r","status":"ready","count":2})");
    check(bool(historyDirectory),"history directory fixture must parse");
    files.receive(ii::core::Value(ii::core::Value::Object{{"type",ii::core::Value("result")},{"id",ii::core::Value(historyOpen)},
        {"accepted",ii::core::Value(true)},{"directory",*historyDirectory}}));
    const auto historyPage=sent.back().find("id")->get().get<std::string>()->get();
    const auto historyRows=fixtureValue(R"([{"name":"first.png","path":"Generation History/first.png","directory":false,"suffix":"png","resident":true},
                                                {"name":"second.png","path":"Generation History/second.png","directory":false,"suffix":"png","resident":true}])");
    check(bool(historyRows),"history entries fixture must parse");
    files.receive(ii::core::Value(ii::core::Value::Object{{"type",ii::core::Value("result")},{"id",ii::core::Value(historyPage)},
        {"accepted",ii::core::Value(true)},{"generation",ii::core::Value("history")},{"revision",ii::core::Value("history-r")},
        {"offset",ii::core::Value(0)},{"count",ii::core::Value(2)},{"entries",*historyRows}}));
    good(view->paint({1100,664}));
    const auto historyRemote=take(embedded->content_item("@lvui/conditional/76"));
    const auto historyPhotos=take(historyRemote.content_item("@lvui/conditional/89"));
    const auto historyModels=take(historyPhotos.content_item("@lvui/conditional/93"));
    const auto historyBranch=take(historyModels.content_item("@lvui/conditional/105"));
    const auto historyGrid=take(historyBranch.content_item("storage-grid"));
    const auto ids=files.gridRows.get();
    const auto firstTile=take(take(historyGrid.keyed_content_item(ids[0].id)).snapshot());
    const auto secondTile=take(take(historyGrid.keyed_content_item(ids[1].id)).snapshot());
    if (std::abs(firstTile.bounds.width-172.8)>0.01 ||
        std::abs(firstTile.bounds.height-firstTile.bounds.width)>0.01 ||
        std::abs(secondTile.bounds.x-firstTile.bounds.x-firstTile.bounds.width-2)>0.01)
        throw std::runtime_error("history gallery geometry: first="+std::to_string(firstTile.bounds.x)+","+
            std::to_string(firstTile.bounds.y)+" "+std::to_string(firstTile.bounds.width)+"×"+
            std::to_string(firstTile.bounds.height)+", second="+std::to_string(secondTile.bounds.x)+","+
            std::to_string(secondTile.bounds.y));
    good(view->input({.kind=ii::gui::WidgetInputKind::context_request,
                      .x=secondTile.bounds.x+5,.y=secondTile.bounds.y+5}));
    const auto itemMenu=take(historyGrid.keyed_content_item(ids[1].id,"history-item-menu"));
    check(take(itemMenu.snapshot()).opened && files.inspectorPath.get()=="Generation History/second.png" &&
          scope->backend_1.is_selected(ids[1].id),
          "the rendered context menu selects the clicked history item");
    good(take(historyGrid.keyed_content_item(ids[1].id,"history-item-info")).activate());
    check(files.historyInfoOpen.get(),"the rendered context command opens the selected file's information");
    files.closeHistoryInformation();
    files.onHistoryMenu=[&] {
        good(take(historyBranch.content_item("history-gallery-actions")).open_for(
            take(historyBranch.content_item("history-gallery-more")),0,22));
    };
    good(take(historyBranch.content_item("history-gallery-more")).activate());
    check(take(take(historyBranch.content_item("history-gallery-actions")).snapshot()).opened,
          "the history toolbar opens its own menu");
    failures=take(scope->binding_diagnostics->failures());
    if (!failures.empty()) throw std::runtime_error("history view binding: "+failures.front().failure.error.message);
    good(view->close());
}
