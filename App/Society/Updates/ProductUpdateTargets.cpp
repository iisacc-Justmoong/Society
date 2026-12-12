#include "ProductUpdateTargets.h"
#include "Shared/InstalledProductName.h"

#include <algorithm>

namespace {
bool safeId(std::string_view id) {
    return !id.empty() && id.size() <= 64 && std::all_of(id.begin(), id.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
    });
}

// A display name becomes a path component; reject separators, dot names and
// control characters rather than trying to normalize them.
bool safeName(std::string_view name) {
    if (name.empty() || name.size() > 128 || name == "." || name == ".." || name.front() == ' ' || name.back() == ' ')
        return false;
    return std::all_of(name.begin(), name.end(), [](char c) {
        const auto byte = static_cast<unsigned char>(c);
        return byte >= 0x20 && byte != 0x7f && c != '/' && c != ':' && c != '\\';
    });
}
}

std::string registeredProductBundleId(std::string_view productId) {
    if (productId == "society") return "com.iisacc.society";
    if (productId == "congregation") return "com.iisacc.congregation.painter";
    if (productId == "dreamscapes") return "com.iisacc.dreamscapes";
    return {};
}

std::vector<ProductUpdateTarget> selectProductUpdateTargets(const std::vector<ProductUpdateCandidate> &candidates,
                                                            std::string_view applications,
                                                            std::string_view userApplications,
                                                            std::string_view societyApplication) {
    std::vector<ProductUpdateTarget> targets;
    for (const auto &candidate : candidates) {
        if (!candidate.installed || !safeId(candidate.id) || !safeName(candidate.name)) continue;
        if (findProductUpdateTarget(targets, candidate.id)) continue;
        const auto registered = registeredProductBundleId(candidate.id);
        // A catalogue may only repeat the registered identity, never replace it.
        if (registered.empty() || (!candidate.bundleId.empty() && candidate.bundleId != registered)) continue;
        if (candidate.id == "society") {
            if (candidate.name != "Society" || societyApplication.empty() ||
                candidate.observedPath != societyApplication ||
                (!societyApplication.ends_with("/Society.app") && !societyApplication.ends_with("/iisacc Society.app"))) continue;
            targets.push_back({candidate.id, candidate.name, registered, std::string(societyApplication)});
            continue;
        }
        auto path = std::string(applications) + "/" + candidate.name + ".app";
        for (const auto &bundle : society::products::bundleNames(candidate.name)) {
            if (candidate.observedPath == std::string(applications) + "/" + bundle ||
                (!userApplications.empty() &&
                 (candidate.observedPath == std::string(userApplications) + "/" + bundle ||
                  candidate.observedPath == std::string(userApplications) + "/iisacc/" + bundle))) {
                path = candidate.observedPath;
                break;
            }
        }
        if (!candidate.observedPath.empty() && candidate.observedPath != path) continue;
        targets.push_back({candidate.id, candidate.name, registered, std::move(path)});
    }
    return targets;
}

const ProductUpdateTarget *findProductUpdateTarget(const std::vector<ProductUpdateTarget> &targets, std::string_view id) {
    const auto found = std::find_if(targets.begin(), targets.end(), [&](const auto &target) { return target.id == id; });
    return found == targets.end() ? nullptr : &*found;
}
