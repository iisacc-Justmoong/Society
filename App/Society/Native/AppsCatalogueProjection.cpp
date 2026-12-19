#include "AppsCatalogueProjection.h"

#include <QVersionNumber>

namespace {
/// Reject a partial parse: malformed input cannot produce an update offer.
QVersionNumber strictVersion(const QString &text, int requiredSegments = 0) {
    qsizetype suffix = 0;
    const auto version = QVersionNumber::fromString(text, &suffix);
    if (version.isNull() || suffix != text.size() ||
        (requiredSegments && version.segmentCount() != requiredSegments)) return {};
    return version;
}
}

std::vector<AppsMainProduct> AppsCatalogueProjection::execute(const AppsCatalogueInput &input) const {
    std::vector<AppsMainProduct> products;
    QSet<QString> seen;
    for (const auto &entry : input.entries) {
        const auto value = entry.toMap();
        const auto id = value.value("id").toString();
        if (id.isEmpty() || (id == QLatin1String("society") && !input.includeSociety) || id.endsWith(QLatin1String(".installer")) ||
            seen.contains(id)) continue;
        const bool installed = value.value("installed").toBool();
        // Managed installs require an app image; a separate installer or Store
        // listing must not enable the in-app Install action.
        const bool storeInstalled = value.value("storeInstalled").toBool();
        const bool storeOffer = value.value("storeInstallAvailable").toBool();
        bool available = storeInstalled ? value.value("actionEnabled").toBool()
            : storeOffer || value.value("managedInstallAvailable", value.value("actionEnabled")).toBool();
        if (!input.knownIds.contains(id) && !installed && !available) continue;
        seen.insert(id);
        const auto minimumText = input.minimumVersions.value(id);
        bool unsupportedSystem = false;
        if (!installed && !minimumText.isEmpty()) {
            const auto minimum = QVersionNumber::fromString(minimumText);
            const auto current = QVersionNumber::fromString(input.systemVersion);
            unsupportedSystem = minimum.isNull() || current.isNull() || QVersionNumber::compare(current, minimum) < 0;
            available = available && !unsupportedSystem;
        }
        const bool userSource = id == QLatin1String("dreamscapes") && input.dreamscapesUsesUserSource;
        auto update = installed && !storeInstalled ? input.updateVersions.value(id) : QString{};
        if (installed && !storeInstalled && update.isEmpty() && !userSource) {
            const auto local = strictVersion(input.installedVersions.value(id), 3);
            const auto publishedText = value.value("publishedVersion").toString();
            const auto published = strictVersion(publishedText, 3);
            const auto minimum = strictVersion(value.value("minimumSystemVersion").toString());
            const auto system = strictVersion(input.systemVersion);
            if (!local.isNull() && !published.isNull() && !minimum.isNull() && !system.isNull() &&
                QVersionNumber::compare(system, minimum) >= 0 && QVersionNumber::compare(published, local) > 0)
                update = publishedText;
        }
        // Existing users must still be able to open the installed app before
        // they configure a user-owned release source through the CLI.
        const bool chooseSource = userSource && !input.dreamscapesUserSourceReady && !installed;
        if (userSource) available = !unsupportedSystem;
        const auto action = chooseSource ? QStringLiteral("Choose release folder") : !update.isEmpty() ? QStringLiteral("Update") : installed
            ? (id == QLatin1String("society") || !available ? QString{} : QStringLiteral("Open"))
            : storeOffer ? QStringLiteral("View in Microsoft Store") : available ? QStringLiteral("Install") : QString{};
        const auto status = chooseSource ? QStringLiteral("Choose your release folder") : !update.isEmpty() ? QStringLiteral("Update %1 available").arg(update) : installed ? QStringLiteral("Installed") : storeOffer ? QStringLiteral("Available in Microsoft Store") : available ? QStringLiteral("Available")
            : unsupportedSystem ? QStringLiteral("Requires macOS %1 or later").arg(minimumText) : QStringLiteral("Not available");
        products.push_back({id.toStdString(), value.value("name").toString().toStdString(),
            value.value("description").toString().toStdString(), status.toStdString(), action.toStdString(),
            value.value("publisher").toString().toStdString(), installed, available, input.icons.value(id)});
        products.back().updateAvailable = !update.isEmpty();
        products.back().chooseReleaseSource = chooseSource;
        products.back().canChooseReleaseSource = userSource && installed;
        products.back().storeDistribution = storeInstalled || storeOffer;
        if (installed && !storeInstalled) products.back().installedPath = value.value("path").toString().toStdString();
    }
    return products;
}
