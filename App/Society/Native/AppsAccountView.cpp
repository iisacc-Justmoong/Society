#include "AppsAccountView.h"
#include "AccountDialog.generated.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <utility>

namespace {
bool loadCatalog(lvui::native::AppStrings &strings, const char *locale) {
    QFile file(QStringLiteral(":/iiAccountManager/native-strings/") + QString::fromLatin1(locale) + QStringLiteral(".json"));
    if (!file.open(QIODevice::ReadOnly) || file.size() > static_cast<qint64>(lvui::native::AppStrings::maximum_catalog_bytes)) return false;
    QJsonParseError error;
    const auto document = QJsonDocument::fromJson(file.readAll(), &error);
    if (error.error != QJsonParseError::NoError || !document.isObject()) return false;
    const auto catalog = document.object();
    if (catalog.value("locale").toString() != QString::fromLatin1(locale) || !catalog.value("strings").isObject()) return false;
    lvui::native::AppStrings::Entries entries;
    const auto values = catalog.value("strings").toObject();
    for (auto it = values.begin(); it != values.end(); ++it) {
        if (!it.value().isString()) return false;
        entries.emplace(it.key().toStdString(), it.value().toString().toStdString());
    }
    return bool(strings.replace_catalog(locale, std::move(entries)));
}
}

std::shared_ptr<lvui::native::AppStrings> appsAccountStrings(std::string_view locale) {
    auto strings = std::make_shared<lvui::native::AppStrings>();
    if (!loadCatalog(*strings, "en") || !loadCatalog(*strings, "ko")) return {};
    (void)strings->set_locale(locale.empty() ? "en" : locale);
    return strings;
}

ii::core::Result<void> buildAppsAccountView(ii::gui::WidgetBuilder &builder, ii::gui::Widget parent,
    std::shared_ptr<iisacc::accounts::presentation::AccountViewModel> model,
    std::shared_ptr<lvui::native::AppStrings> strings) {
    using Backend = iisacc::accounts::presentation::AccountBackend;
    if (!model || !strings) return ii::core::fail(ii::core::ErrorCode::invalid_argument, "Account view dependencies are unavailable");
    // Each generated view owns internal widget IDs. A separate content
    // generation keeps those IDs isolated while the sheet remains a modal
    // descendant of the application window.
    auto slot = builder.content_host(parent, "apps010-account-host", {});
    if (!slot) return std::unexpected(slot.error());
    // The closed sheet has no input target. Let pointer events reach the Apps
    // tree underneath; an open modal sheet still owns the input route.
    if (auto result = slot->set_content_input_passthrough(true); !result) return result;
    return slot->set_content([model = std::move(model), strings = std::move(strings)](ii::gui::WidgetBuilder &child) {
        const auto factories = lvui::native::BackendFactories{}.with_app_strings(strings)
            .with<Backend>([model] { return Backend(model); });
        return lvui_generated::AccountDialog::build(child, {}, {}, nullptr, factories);
    });
}
