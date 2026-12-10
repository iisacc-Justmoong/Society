#include "Society/Native/AppsAccountView.h"
#include "Society/Native/AppsMainViewModel.h"
#include "AppsMain.generated.h"
#include <QCoreApplication>
#include <iiGUI>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
void check(bool value, const char *message) { if (!value) throw std::runtime_error(message); }
template<class T> T take(ii::core::Result<T> value) {
    if (!value) {
        auto message = value.error().message;
        if (value.error().cause) {
            try { std::rethrow_exception(value.error().cause); }
            catch (const std::exception &error) { message += ": "; message += error.what(); }
        }
        throw std::runtime_error(message);
    }
    return std::move(*value);
}
void good(ii::core::Result<void> value) { if (!value) throw std::runtime_error(value.error().message); }

/// An inert paint target exercises the real generated tree without an OS window.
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
/// The real host injects its icon catalog; this inert catalog avoids file I/O.
struct Icons final : lvui::IconSource {
    lvui::IconResult<std::shared_ptr<const lvui::IconAsset>> resolve(std::string_view) const override { return image; }
    std::uint64_t revision() const noexcept override { return 1; }
    std::shared_ptr<const lvui::IconAsset> image = std::make_shared<const lvui::IconAsset>(
        lvui::IconAsset{R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="12" height="12"/>)svg"});
};
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    using View = lvui_generated::AppsMain;
    using namespace iisacc::accounts::presentation;
    auto strings = appsAccountStrings("en");
    check(bool(strings), "the bundled SDK account strings must load");
    auto model = std::make_shared<AccountViewModel>();
    model->motionEnabled.set(false);
    std::string email, password;
    AccountActions actions;
    actions.navigate = [model](Screen screen) { (void)model->update.send({.screen = screen}); };
    actions.login = [&](std::string_view first, std::string_view second) {
        email = first; password = second; return true;
    };
    model->setActions(std::move(actions));

    ii::runtime::EventLoop loop;
    ii::runtime::FrameLoop frames(loop);
    std::shared_ptr<View::Scope> scope;
    int installedClicks = 0;
    auto view = take(ii::gui::PaintView::create(std::make_shared<Device>(), [&](ii::gui::WidgetBuilder &builder) {
        auto root = builder.zstack({}, "apps010-root", {.alignment = ii::gui::StackAlignment::stretch});
        if (!root) return ii::core::Result<void>(std::unexpected(root.error()));
        auto apps = View::build_window_content(builder, *root, [&](View::Scope &value) {
            auto &vm = value.backend_0;
            vm.iconSource = std::make_shared<Icons>();
            (void)vm.execute({.kind = AppsMainCommand::Kind::accountState, .text = strings->get("account.sign_in"), .accountReady = true});
            vm.openAccount = [model] { (void)model->update.send({.screen = Screen::login}); };
            vm.openNotifications = [] {};
            vm.dragWindow = [](const ii::gui::WidgetInput &) -> ii::core::Result<bool> { return false; };
            vm.showAll = [] {}; vm.showInstalled = [&] { ++installedClicks; }; vm.primaryAction = [] {}; vm.retryCatalogue = [] {};
            vm.searchChanged = [](const std::string &) {};
            vm.selectProduct = [](const std::string &) { return [] {}; };
        }, &scope);
        if (!apps) return apps;
        return buildAppsAccountView(builder, *root, model, strings);
    }, View::appearance(), ii::gui::PaintViewServices{.events = &loop, .frames = &frames}));
    (void)scope->backend_0.execute({.kind = AppsMainCommand::Kind::resize, .width = 1100, .height = 720});
    good(view->paint({1100, 720}));
    const auto installed = take(take(view->find("apps010-installed")).snapshot());
    const auto x = installed.bounds.x + installed.bounds.width / 2;
    const auto y = installed.bounds.y + installed.bounds.height / 2;
    good(view->input({.kind = ii::gui::WidgetInputKind::pointer_down, .x = x, .y = y, .buttons = 1}));
    good(view->input({.kind = ii::gui::WidgetInputKind::pointer_up, .x = x, .y = y}));
    check(installedClicks == 1, "the closed account overlay must not intercept a pointer click on the Apps sidebar");
    auto accountEntry = take(view->find("apps010-account"));
    const auto account = take(accountEntry.snapshot());
    const auto accountX = account.bounds.x + account.bounds.width / 2;
    const auto accountY = account.bounds.y + account.bounds.height / 2;
    good(view->input({.kind = ii::gui::WidgetInputKind::pointer_down, .x = accountX, .y = accountY, .buttons = 1}));
    good(view->input({.kind = ii::gui::WidgetInputKind::pointer_up, .x = accountX, .y = accountY}));
    good(view->paint({1100, 720}));
    auto accountHost = take(view->find("apps010-account-host"));
    auto sheet = take(accountHost.content_item("accountDialog"));
    check(take(sheet.snapshot()).opened && model->showLogin.get(), "the account entry must open the SDK login sheet");
    check(!accountEntry.activate(), "the modal sheet must block background actions");
    std::optional<ii::gui::Widget> loginButton, passwordField;
    for (int index = 0; index != 256 && !loginButton; ++index) {
        auto branch = sheet.popup_content("@lvui/conditional/" + std::to_string(index));
        if (!branch) continue;
        auto button = branch->content_item("login");
        if (!button) continue;
        loginButton = *button;
        auto password = branch->content_item("loginPassword");
        if (password) passwordField = *password;
    }
    check(loginButton.has_value() && passwordField.has_value(), "the SDK login form must contain its input and submit action");
    check(take(passwordField->snapshot()).password, "the password input must be masked");
    model->loginEmail.set("builder@example.com");
    model->loginPassword.set("FixtureOnly1!");
    good(loginButton->activate());
    check(email == "builder@example.com" && password == "FixtureOnly1!", "the SDK sheet must submit the entered credentials");
    check(model->loginPassword.get().empty(), "the presentation model must clear the visible password after submission");
    good(take(sheet.popup_content("close")).activate());
    check(!model->open.get(), "close must dismiss the account sheet");
    good(view->paint({1100, 720}));
    good(view->input({.kind = ii::gui::WidgetInputKind::pointer_down, .x = x, .y = y, .buttons = 1}));
    good(view->input({.kind = ii::gui::WidgetInputKind::pointer_up, .x = x, .y = y}));
    check(installedClicks == 2, "closing the account sheet must restore pointer input to the Apps sidebar");
    good(view->close());
}
