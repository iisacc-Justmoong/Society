#pragma once

#include <iiAccountManager/AccountViewModel.h>
#include <iiGUI>
#include <LVUI>
#include <memory>
#include <string_view>

/// Load the SDK's bundled English and Korean catalogues. A missing or invalid
/// catalogue returns no object, so the caller cannot present untranslated UI.
[[nodiscard]] std::shared_ptr<lvui::native::AppStrings> appsAccountStrings(std::string_view locale);

/// Add the SDK's existing account sheet in an isolated child generation so its
/// generated identifiers cannot collide with the caller's tree. The owner
/// retains the model and serializes updates on the widget tree's UI thread.
[[nodiscard]] ii::core::Result<void> buildAppsAccountView(
    ii::gui::WidgetBuilder &builder, ii::gui::Widget parent,
    std::shared_ptr<iisacc::accounts::presentation::AccountViewModel> model,
    std::shared_ptr<lvui::native::AppStrings> strings);
