#include "NativePreferencesUpdate.generated.h"
#include <iiGUI>
#include <memory>
#include <stdexcept>

namespace {
void check(bool value) { if (!value) throw std::runtime_error("Preferences update view contract failed"); }
template<class T> T take(ii::core::Result<T> result) {
    if (!result) throw std::runtime_error(result.error().message);
    return std::move(*result);
}
void good(ii::core::Result<void> result) { if (!result) throw std::runtime_error(result.error().message); }
struct Device final : ii::gui::PaintDevice {
    ii::gui::PaintCapabilities capabilities() const noexcept override { return {}; }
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
}

int main() {
    using View = lvui_generated::NativePreferencesUpdate;
    std::shared_ptr<View::Scope> scope;
    int checks = 0, updates = 0, cancellations = 0;
    auto view = take(ii::gui::PaintView::create(std::make_shared<Device>(), [&](auto &builder) {
        return View::build(builder, {}, [&](auto &value) {
            auto &vm = value.backend_0;
            vm.title.set("Software update"); vm.status.set("Ready");
            vm.checkText.set("Check for updates"); vm.updateText.set("Update");
            vm.cancelText.set("Cancel");
            vm.width.set(440); vm.check = [&] { ++checks; }; vm.prepare = [&] { ++updates; };
            vm.cancel = [&] { ++cancellations; };
        }, &scope);
    }, View::appearance()));
    good(view->paint({440, 180}));
    auto button = take(view->find("preferences-check-updates"));
    check(take(button.snapshot()).text == "Check for updates");
    good(button.activate()); check(checks == 1);
    auto &vm = scope->backend_0;
    vm.available.set(true); vm.canPrepare.set(false); vm.status.set("Unavailable");
    good(view->paint({440, 180}));
    check(take(take(view->find("preferences-update-status")).snapshot()).text == "Unavailable");
    check(!take(take(view->find("preferences-install-update")).snapshot()).enabled);
    vm.canPrepare.set(true);
    good(view->paint({440, 180}));
    good(take(view->find("preferences-install-update")).activate()); check(updates == 1);
    vm.width.set(220);
    vm.status.set("A long update status should remain readable in a narrow preferences window.");
    good(view->paint({220, 300}));
    const auto status = take(take(view->find("preferences-update-status")).snapshot());
    const auto checkButton = take(take(view->find("preferences-check-updates")).snapshot());
    const auto download = take(take(view->find("preferences-install-update")).snapshot());
    check(checkButton.bounds.y >= status.bounds.y + status.bounds.height);
    check(download.bounds.y >= checkButton.bounds.y + checkButton.bounds.height);
    check(download.bounds.x + download.bounds.width <= 220);
    vm.checking.set(true); vm.canCancel.set(true); good(view->paint({220, 300}));
    check(!take(take(view->find("preferences-check-updates")).snapshot()).enabled);
    check(!take(take(view->find("preferences-install-update")).snapshot()).visible);
    good(take(view->find("preferences-cancel-update")).activate()); check(cancellations == 1);
    good(view->close());
}
