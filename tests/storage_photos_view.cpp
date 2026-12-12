#include "StoragePhotos.generated.h"
#include <iiGUI/PaintView.h>
#include <algorithm>
#include <cmath>
#include <memory>
#include <source_location>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {
void check(bool condition, const char *message) { if (!condition) throw std::runtime_error(message); }
template<class T> T take(ii::core::Result<T> result, const std::source_location where=std::source_location::current()) {
    if (!result) {
        if (result.error().cause) std::rethrow_exception(result.error().cause);
        throw std::runtime_error(result.error().message+" at line "+std::to_string(where.line()));
    }
    return std::move(*result);
}
void good(ii::core::Result<void> result) {
    if (!result) {
        if (result.error().cause) std::rethrow_exception(result.error().cause);
        throw std::runtime_error(result.error().message);
    }
}
struct Device final : ii::gui::PaintDevice {
    std::shared_ptr<const ii::gui::RasterImage> expectedImage;
    bool drewPreview=false;
    ii::gui::PaintCapabilities capabilities() const noexcept override {
        return {.api=ii::gui::GraphicsApi::vulkan,.hardware=true,.native_api=true,
                .backdrop=true,.shadow=true,.content_transform=true,.scene_sources=true};
    }
    ii::core::Result<void> begin_frame(const ii::gui::PaintFrameInfo &) override {return {};}
    ii::core::Result<void> begin_scene(const ii::gui::PaintSceneInfo &) override {return {};}
    ii::core::Result<void> end_scene() override {return {};}
    ii::core::Result<void> begin_layer(const ii::gui::PaintLayerInfo &) override {return {};}
    ii::core::Result<void> draw_panels(std::span<const ii::gui::Panel>) override {return {};}
    ii::core::Result<void> draw_text(std::span<const ii::gui::TextRun>) override {return {};}
    ii::core::Result<void> draw_images(std::span<const ii::gui::ImageRun> images) override {
        for (const auto &image:images) if (image.image==expectedImage) drewPreview=true;
        return {};
    }
    ii::core::Result<void> end_layer() override {return {};}
    ii::core::Result<void> present() override {return {};}
    void abort_frame() noexcept override {}
};
struct Resolver final : lvui::native::ImageResolver<ii::gui::RasterImage> {
    std::shared_ptr<const ii::gui::RasterImage> imageData;
    mutable int requests=0;
    std::shared_ptr<const ii::gui::RasterImage> image(std::string_view source,std::uint32_t,std::uint32_t) const override {
        if (source!="file:///fixture-preview.jpg") return {};
        ++requests; return imageData;
    }
};
}

int main() {
    using namespace iiPhotoLibrary::presentation;
    using View=lvui_generated::StoragePhotos;
    auto model=std::make_shared<PhotoViewModel>();
    model->thumbnailSize.set(100); model->viewportWidth.set(900); model->viewportHeight.set(720);
    model->motionEnabled.set(false);
    std::vector<std::string> copied, added;
    PhotoActions handlers;
    handlers.use=[&](PhotoUse operation,std::string_view id){if(operation==PhotoUse::copy)copied.emplace_back(id);};
    handlers.addFiles=[&](const auto &files){added=files;};
    model->setActions(std::move(handlers));
    PhotoState state{.active=true,.canShare=true,.access="authorized"};
    for (int i=0;i<80;++i) state.entries.push_back({.id="photo-"+std::to_string(i),
        .galleryKey="key-"+std::to_string(i),.name="Photo "+std::to_string(i)});
    state.entries.front().preview="file:///fixture-preview.jpg"; state.entries.front().previewRevision="1";
    const auto published=model->update.send(state);
    check(published && *published,"photo snapshot was rejected");

    auto strings=std::make_shared<lvui::native::AppStrings>();
    good(strings->replace_catalog("en",{{"photo.title","Photos"},{"photo.size","Thumbnail size"},
        {"photo.copy","Copy"},{"photo.open","View original"},{"photo.duplicate","Duplicate"},
        {"photo.share","Share"},{"photo.trash","Move to trash"},{"photo.information","Information"},
        {"photo.import_library","Import photo library"},{"photo.add","Add photos"},{"photo.refresh","Refresh"},
        {"photo.field_type","Type: {value}"},{"photo.field_size","Size: {value}"},
        {"photo.field_created","Created: {value}"},{"photo.image","Photo"},{"photo.video","Video"},
        {"photo.unit_bytes","{value} bytes"},{"photo.unit_kb","{value} KB"},
        {"photo.unit_mb","{value} MB"},{"photo.unit_gb","{value} GB"}}));
    auto images=std::make_shared<lvui::native::ImageServices<ii::gui::RasterImage>>();
    auto resolver=std::make_shared<Resolver>();
    resolver->imageData=take(ii::gui::rgba_image(1,1,{255,0,0,255})); images->resolver.set(resolver);
    ii::runtime::EventLoop eventLoop; ii::gui::Widget root;
    auto actions=std::make_shared<society::native::NativePhotoGalleryControls>();
    actions->canPaste=true;
    actions->paste=[model] {society::native::pasteNativePhotoFiles(*model,{"/fixture/import.png"});};
    actions->showInformation=[model] {society::native::showNativePhotoInformation(*model);};
    actions->showMenu=[&] {
        const auto anchor=take(root.content_item("photo-gallery-more"));
        const auto menu=take(root.content_item("photo-gallery-actions"));
        good(menu.open_for(anchor,0,22));
    };
    auto factories=lvui::native::BackendFactories{}.with_app_strings(strings)
        .with<PhotoBackend>([model]{return PhotoBackend(model);})
        .with<society::native::NativePhotoGalleryControls>([actions]{return *actions;})
        .with<std::shared_ptr<lvui::native::ImageServices<ii::gui::RasterImage>>>([images]{return images;});
    std::shared_ptr<View::Scope> scope;
    auto device=std::make_shared<Device>(); device->expectedImage=resolver->imageData;
    auto view=take(ii::gui::PaintView::create(device,[&](ii::gui::WidgetBuilder &builder)->ii::core::Result<void>{
        root=take(builder.content_host({},"host",{900,720}));
        return root.set_content([&](auto &inner){return View::build(inner,{}, {},&scope,factories);});
    },{},ii::gui::PaintViewServices{.events=&eventLoop}));
    good(view->paint({900,720}));
    const auto header=take(take(root.content_item("photo-gallery-header")).snapshot());
    check(header.bounds.height==56,"photo gallery has the specified title row");
    auto grid=take(root.content_item("photoGrid")), scroll=take(root.content_item("photoGrid/viewport"));
    good(scroll.set_scroll_offset(0));
    good(view->paint({900,720}));
    check(resolver->requests>0 && device->drewPreview,"a provider preview reaches the gallery painter");
    if (!grid.keyed_content_item("photo-0")) {
        const auto host=take(root.snapshot()), gallery=take(grid.snapshot()), viewport=take(scroll.snapshot());
        throw std::runtime_error("photo grid unavailable: rows="+std::to_string(model->rows.get().size())+
            " host="+std::to_string(host.bounds.width)+"x"+std::to_string(host.bounds.height)+
            " grid="+std::to_string(gallery.bounds.width)+"x"+std::to_string(gallery.bounds.height)+
            " viewport="+std::to_string(viewport.bounds.width)+"x"+std::to_string(viewport.bounds.height));
    }
    const auto first=take(take(grid.keyed_content_item("photo-0")).snapshot()).bounds;
    const auto second=take(take(grid.keyed_content_item("photo-1")).snapshot()).bounds;
    check(std::abs(first.width-110.75)<0.1 && std::abs(first.height-first.width)<0.1 &&
          std::abs(second.x-(first.x+first.width)-2)<0.1,"photo cells are square with a two-pixel gap");
    good(view->input({.kind=ii::gui::WidgetInputKind::context_request,.x=second.x+5,.y=second.y+5}));
    auto menu=take(grid.keyed_content_item("photo-1","photoMenu"));
    check(take(menu.snapshot()).opened && model->selectedId.get()=="photo-1" && !model->informationOpen.get(),
          "right-click selects the targeted photo without opening information");
    good(take(grid.keyed_content_item("photo-1","photoCopy")).activate());
    check(copied==std::vector<std::string>{"photo-1"},"the menu acts on the right-clicked photo");
    const ii::gui::WidgetInput down{.kind=ii::gui::WidgetInputKind::pointer_down,
        .x=first.x+5,.y=first.y+5,.buttons=1};
    good(view->input(down)); auto up=down; up.kind=ii::gui::WidgetInputKind::pointer_up; good(view->input(up));
    check(model->selectedId.get()=="photo-0" && model->informationOpen.get(),
          "clicking a photo preserves the existing preview interaction");
    model->closeInformation();
    good(take(root.content_item("photo-gallery-more")).activate());
    check(take(take(root.content_item("photo-gallery-actions")).snapshot()).opened,"the more button opens its menu");
    actions->paste();
    check(added==std::vector<std::string>{"/fixture/import.png"},"paste goes through the photo provider");
    actions->showInformation(); check(model->informationOpen.get(),"information uses the selected SDK photo");
    model->closeInformation(); good(take(root.content_item("photo-gallery-actions")).close_popup());
    const auto slider=take(take(root.content_item("photoSizeSlider")).snapshot()).bounds;
    const ii::gui::WidgetInput sliderDown{.kind=ii::gui::WidgetInputKind::pointer_down,
        .x=slider.x+slider.width*0.8,.y=slider.y+slider.height/2,.buttons=1};
    good(view->input(sliderDown)); auto sliderUp=sliderDown; sliderUp.kind=ii::gui::WidgetInputKind::pointer_up;
    good(view->input(sliderUp));
    check(model->thumbnailSize.get()>100,"the slider changes the gallery zoom");
    state.entries.clear(); state.status="No photos";
    const auto emptied=model->update.send(state); check(emptied && *emptied,"empty photo snapshot was rejected");
    good(view->paint({900,720}));
    const auto status=take(take(root.content_item("photoStatus")).snapshot()).bounds;
    check(status.y>=56 && status.y+status.height<=720,"the empty gallery keeps its status in the visible viewport");
    const auto failures=take(scope->binding_diagnostics->failures());
    check(failures.empty(),"photo gallery bindings failed");
    good(view->close());
}
