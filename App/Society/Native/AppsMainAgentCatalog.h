#pragma once

#include "AppsMainViewModel.h"

#include <QJsonArray>
#include <QJsonObject>

/// Convert a supplied catalogue observation to machine-readable values. The
/// output grants no installation or launch authority and owns its strings.
struct AppsMainAgentCatalog final {
    [[nodiscard]] QJsonArray execute(const std::vector<AppsMainProduct> &products) const {
        QJsonArray result;
        for (const auto &product : products) {
            result.append(QJsonObject{
                {"id", QString::fromStdString(product.id)}, {"name", QString::fromStdString(product.name)},
                {"description", QString::fromStdString(product.description)},
                {"status", QString::fromStdString(product.status)}, {"action", QString::fromStdString(product.action)},
                {"publisher", QString::fromStdString(product.publisher)},
                {"installed", product.installed}, {"available", product.available},
                {"canChooseReleaseSource", product.canChooseReleaseSource},
                {"storeDistribution", product.storeDistribution}});
        }
        return result;
    }
};
