#pragma once

#include <string>
#include <string_view>
#include <vector>

/// One catalogue row as observed on this device. Values only; no authority.
struct ProductUpdateCandidate final {
    std::string id, name, observedPath, bundleId;
    bool installed = false;
};

/// A product whose installed tree may be used as an incremental update base.
/// The path and bundle identity must be checked again before any application.
struct ProductUpdateTarget final {
    std::string id, name, bundleId, path;
    friend bool operator==(const ProductUpdateTarget &, const ProductUpdateTarget &) = default;
};

/// The bundle identifier registered for an iisacc product, or empty. It is the
/// same identity the local license broker accepts for that product.
[[nodiscard]] std::string registeredProductBundleId(std::string_view productId);

/// Select update targets from catalogue rows. Society is accepted only at the
/// explicitly supplied current bundle path. Other rows must be installed,
/// registered and inside the supplied Applications folders. Callers validate
/// each observed bundle before use; the first row for an id wins.
[[nodiscard]] std::vector<ProductUpdateTarget> selectProductUpdateTargets(
    const std::vector<ProductUpdateCandidate> &candidates, std::string_view applications = "/Applications",
    std::string_view userApplications = {}, std::string_view societyApplication = {});

/// The target with the given id, or nullptr. The pointer borrows from targets.
[[nodiscard]] const ProductUpdateTarget *findProductUpdateTarget(
    const std::vector<ProductUpdateTarget> &targets, std::string_view id);
