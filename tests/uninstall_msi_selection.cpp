#include "Uninstaller/UninstallMsiSelection.h"

#include <filesystem>
#include <iostream>
#include <stdexcept>

using namespace society::uninstall;
namespace fs = std::filesystem;

int main() {
    try {
        const auto root = fs::absolute(fs::path(SOCIETY_TEST_DIRECTORY)) / "Society";
        const std::string guid = "{01234567-89AB-CDEF-0123-456789ABCDEF}";
        const auto chosen = selectSocietyMsi(root, {{guid, "Society", root},
            {"{11234567-89AB-CDEF-0123-456789ABCDEF}", "Other", root},
            {"{21234567-89AB-CDEF-0123-456789ABCDEF}", "Society", root / "Other"}});
        if (!chosen.ok || chosen.productCode != guid) throw std::runtime_error("The exact installed MSI was not selected");
        if (selectSocietyMsi(root, {{guid, "Society", root}, {guid, "Society", root}}).ok)
            throw std::runtime_error("An ambiguous MSI was accepted");
        if (selectSocietyMsi(root, {{"bad-code", "Society", root}}).ok)
            throw std::runtime_error("An invalid product code was accepted");
        if (selectSocietyMsi(root, {{guid, "Society", root / "Other"}}).ok)
            throw std::runtime_error("A different install location was accepted");
        std::cout << "UNINSTALL_MSI_SELECTION_OK\n";
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
