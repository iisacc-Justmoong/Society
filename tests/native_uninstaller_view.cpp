#include "NativeUninstaller.generated.h"
#include <iiGUI>

#include <memory>
#include <stdexcept>
#include <string>

namespace {
void check(bool condition, const char *message) { if (!condition) throw std::runtime_error(message); }
template<class T> T take(ii::core::Result<T> value) {
    if (!value) throw std::runtime_error(value.error().message);
    return std::move(*value);
}
void good(ii::core::Result<void> value) { if (!value) throw std::runtime_error(value.error().message); }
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
    using View = lvui_generated::NativeUninstaller;
    std::shared_ptr<View::Scope> scope;
    int continueCount = 0, removeCount = 0, cancelCount = 0, closeCount = 0;
    auto view = take(ii::gui::PaintView::create(std::make_shared<Device>(), [&](auto &builder) {
        return View::build(builder, {}, [&](auto &value) {
            auto &vm = value.backend_0;
            vm.title.set("Remove Society"); vm.reviewText.set("Personal files and models are preserved.");
            vm.confirmText.set("Remove Society and its application data?"); vm.resultText.set("Removal result");
            vm.continueText.set("Continue"); vm.removeText.set("Remove");
            vm.cancelText.set("Cancel"); vm.closeText.set("Close");
            vm.review.set(true);
            vm.continueAction = [&] { ++continueCount; }; vm.removeAction = [&] { ++removeCount; };
            vm.cancelAction = [&] { ++cancelCount; }; vm.closeAction = [&] { ++closeCount; };
        }, &scope);
    }, View::appearance()));
    good(view->paint({640, 260}));
    check(take(take(view->find("uninstall-review")).snapshot()).visible, "The review is missing");
    check(!take(take(view->find("uninstall-remove")).snapshot()).visible, "Deletion appeared before confirmation");
    auto &vm = scope->backend_0;
    std::string manyPaths;
    for (int index = 0; index < 40; ++index) manyPaths += "/fixture/data/" + std::to_string(index) + "\n";
    vm.reviewText.set(manyPaths);
    good(view->paint({640, 260}));
    const auto body = take(take(view->find("uninstall-body")).snapshot());
    const auto proceed = take(take(view->find("uninstall-continue")).snapshot());
    check(body.bounds.height > 0 && body.content_height > body.bounds.height &&
              proceed.bounds.y >= body.bounds.y + body.bounds.height && proceed.bounds.y + proceed.bounds.height <= 260,
          "A long review hid the confirmation controls or could not scroll");
    good(take(view->find("uninstall-continue")).activate());
    check(continueCount == 1 && removeCount == 0, "Review performed removal");
    vm.review.set(false); vm.confirm.set(true);
    good(view->paint({640, 260}));
    check(take(take(view->find("uninstall-remove")).snapshot()).visible, "The confirmation action is missing");
    good(take(view->find("uninstall-remove")).activate());
    check(removeCount == 1, "Confirmed removal did not reach its injected action");
    vm.confirm.set(false); vm.result.set(true);
    good(view->paint({640, 260}));
    check(take(take(view->find("uninstall-result")).snapshot()).visible, "The result is missing");
    check(!take(take(view->find("uninstall-remove")).snapshot()).visible, "Removal remained available after completion");
    good(take(view->find("uninstall-close")).activate()); check(closeCount == 1 && cancelCount == 0, "Close action failed");
    good(view->close());
}
