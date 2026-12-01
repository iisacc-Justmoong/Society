#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace society::uninstall {

/// Values are supplied by the Windows Installer registry, not from a remote
/// source. A product name alone does not grant uninstall authority.
struct MsiProduct final {
    std::string productCode;
    std::string productName;
    std::filesystem::path installationRoot;
};
struct MsiSelectionResult final {
    bool ok = false;
    std::string error;
    std::string productCode;
};

/// Product codes have a fixed GUID representation and cannot contain command
/// syntax. This validation does not imply that a product is installed.
[[nodiscard]] bool validMsiProductCode(const std::string &);

/// Select exactly one well-formed Society MSI whose installation directory
/// matches the independently derived product root. Ambiguity fails closed.
[[nodiscard]] MsiSelectionResult selectSocietyMsi(const std::filesystem::path &productRoot,
                                                 const std::vector<MsiProduct> &products);

} // namespace society::uninstall
