#include "UninstallMsiSelection.h"
#include "Shared/SocietyPathComparison.h"

#include <cctype>

namespace society::uninstall {
bool validMsiProductCode(const std::string &value) {
    if (value.size() != 38 || value.front() != '{' || value.back() != '}') return false;
    for (std::size_t index = 1; index < 37; ++index) {
        if (index == 9 || index == 14 || index == 19 || index == 24) {
            if (value[index] != '-') return false;
        } else if (!std::isxdigit(static_cast<unsigned char>(value[index]))) return false;
    }
    return true;
}
namespace {
std::filesystem::path normalized(std::filesystem::path path) {
    path = path.lexically_normal();
    while (path != path.root_path() && path.filename().empty()) path = path.parent_path();
    return path;
}
}

MsiSelectionResult selectSocietyMsi(const std::filesystem::path &root, const std::vector<MsiProduct> &products) {
    MsiSelectionResult result;
    const auto expected = normalized(root);
    if (!expected.is_absolute() || expected == expected.root_path()) {
        result.error = "The Society product directory is invalid."; return result;
    }
    for (const auto &product : products) {
        const auto actual = normalized(product.installationRoot);
        if (product.productName != "Society" || !actual.is_absolute() ||
            !pathPrefix(actual, expected) || !pathPrefix(expected, actual)) continue;
        if (!validMsiProductCode(product.productCode) || !result.productCode.empty()) {
            result.error = "The Society Windows Installer registration is invalid or ambiguous."; return result;
        }
        result.productCode = product.productCode;
    }
    if (result.productCode.empty()) { result.error = "No matching Society Windows Installer registration was found."; return result; }
    result.ok = true;
    return result;
}

} // namespace society::uninstall
