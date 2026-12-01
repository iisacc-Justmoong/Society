#include "UninstallPlatform.h"
#if defined(_WIN32)
#include "Shared/UninstallWindowsFiles.h"
#endif

#if !defined(__APPLE__)
#include <fstream>
#include <system_error>

namespace society::uninstall {
namespace {
bool marker(const std::filesystem::path &path, const char *expected) {
    std::error_code error;
    const auto status = std::filesystem::symlink_status(path, error);
    if (error || !std::filesystem::is_regular_file(status) || std::filesystem::is_symlink(status)) return false;
    std::ifstream input(path, std::ios::binary);
    std::string text(128, '\0');
    input.read(text.data(), static_cast<std::streamsize>(text.size()));
    text.resize(static_cast<std::size_t>(input.gcount()));
    return input.eof() && text == expected;
}
}

UninstallStepResult validateSocietyInstallation(const InstallationLayoutResult &layout) {
    if (!layout.ok || !marker(layout.productRoot / ".iisdkbuilder-package", "iiSDKBuilder product package\n"))
        return {false, "The Society product installation marker is missing or invalid."};
    for (const auto &package : layout.packages) {
        std::error_code error;
        const auto status = std::filesystem::symlink_status(package, error);
        if (error == std::errc::no_such_file_or_directory || status.type() == std::filesystem::file_type::not_found) continue;
        if (error || !std::filesystem::is_directory(status) || std::filesystem::is_symlink(status) ||
            !marker(package / ".iisdkbuilder-package", "iiSDKBuilder runtime package\n"))
            return {false, "A Society application package is missing its ownership marker or is redirected."};
#if defined(_WIN32)
        std::string detail;
        if (!windows::verifyInstalledTree(package, detail)) return {false, detail};
#endif
    }
    return {true, {}};
}

UninstallStepResult disableSocietyServices(const InstallationLayoutResult &layout) {
    if (!layout.ok) return {false, "The Society installation layout is invalid."};
    // The current Windows and Linux distributions do not register a login
    // service. Running helpers are retired by the separate process step.
    return {true, {}};
}

UninstallStepResult stopLegacySocietyProcess(std::uint64_t pid, bool mainApp) {
    if (pid <= 1) return {false, "The process identifier is invalid."};
    return {false, mainApp ? "Close the older Society application and retry."
                           : "Stop the older Society background process and retry."};
}

} // namespace society::uninstall
#endif
