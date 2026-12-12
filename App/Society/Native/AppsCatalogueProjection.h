#pragma once

#include "AppsMainViewModel.h"

#include <QHash>
#include <QSet>
#include <QVariantList>

/// All values are provided by the composition root. Images are shared
/// read-only; identifiers select only already loaded resources.
struct AppsCatalogueInput final {
    QVariantList entries;
    QSet<QString> knownIds;
    QHash<QString, std::shared_ptr<const ii::gui::RasterImage>> icons;
    QHash<QString, QString> minimumVersions;
    // Only identities inspected at an allowed installation path belong here.
    // These values allow a published release to be displayed before sign-in;
    // they never authorize or initiate a download.
    QHash<QString, QString> installedVersions;
    // Versions are supplied only after an authenticated update check and
    // comparison with the currently observed local application identity.
    QHash<QString, QString> updateVersions;
    QString systemVersion;
    bool includeSociety = false;
    // A local release source is explicitly selected and independently verified;
    // it does not provide automatic access to the publisher's download host.
    bool dreamscapesUsesUserSource = false;
    bool dreamscapesUserSourceReady = false;
};

/// Projects the existing catalogue into 0.1.0 product values. This object
/// performs no I/O, holds no external reference, and does not grant a launch.
struct AppsCatalogueProjection final {
    [[nodiscard]] std::vector<AppsMainProduct> execute(const AppsCatalogueInput &input) const;
};
