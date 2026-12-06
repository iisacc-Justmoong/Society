#include "AppsCatalogueProjection.h"

#include <QVersionNumber>

std::vector<AppsMainProduct> AppsCatalogueProjection::execute(const AppsCatalogueInput &input) const {
    std::vector<AppsMainProduct> products;
    QSet<QString> seen;
    for (const auto &entry : input.entries) {
        const auto value = entry.toMap();
        const auto id = value.value("id").toString();
        if (id.isEmpty() || id == QLatin1String("society") || id.endsWith(QLatin1String(".installer")) ||
            seen.contains(id)) continue;
        const bool installed = value.value("installed").toBool();
        bool available = value.value("actionEnabled").toBool();
        if (!input.knownIds.contains(id) && !installed && !available) continue;
        seen.insert(id);
        const auto minimumText = input.minimumVersions.value(id);
        if (!installed && !minimumText.isEmpty()) {
            const auto minimum = QVersionNumber::fromString(minimumText);
            const auto current = QVersionNumber::fromString(input.systemVersion);
            available = available && !minimum.isNull() && !current.isNull() && QVersionNumber::compare(current, minimum) >= 0;
        }
        const auto action = installed ? QStringLiteral("Open") : available ? QStringLiteral("Install") : QString{};
        const auto status = installed ? QStringLiteral("Installed") : available ? QStringLiteral("Available")
            : !minimumText.isEmpty() ? QStringLiteral("Requires macOS %1 or later").arg(minimumText) : QStringLiteral("Not available");
        products.push_back({id.toStdString(), value.value("name").toString().toStdString(),
            value.value("description").toString().toStdString(), status.toStdString(), action.toStdString(),
            value.value("publisher").toString().toStdString(), installed, available, input.icons.value(id)});
    }
    return products;
}
