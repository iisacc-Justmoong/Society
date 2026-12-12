#include "Uninstaller/UninstallInstallation.h"

#include <filesystem>
#include <iostream>
#include <stdexcept>

using namespace society::uninstall;
namespace fs = std::filesystem;

int main() {
    try {
        const fs::path root = fs::absolute(fs::path(SOCIETY_TEST_DIRECTORY)) / "Product";
        const auto macSelf = root / "Uninstaller.app" / "Contents" / "MacOS" / "Uninstaller";
        const auto mac = installationLayout(DesktopPlatform::MacOS, macSelf);
        if (!mac.ok || mac.productRoot != root || mac.selfPackage != root / "Uninstaller.app" ||
            mac.societyExecutable != root / "Society.app" / "Contents" / "MacOS" / "Society" || mac.packages.size() != 3)
            throw std::runtime_error("macOS product layout is incorrect");
        const auto branded = installationLayout(DesktopPlatform::MacOS, macSelf, "iisacc Society.app");
        if (!branded.ok || branded.societyExecutable != root / "iisacc Society.app/Contents/MacOS/Society" ||
            branded.packages.front() != root / "iisacc Society.app" ||
            installationLayout(DesktopPlatform::MacOS, macSelf, "../Other.app").ok)
            throw std::runtime_error("branded macOS layout or name validation is incorrect");
        const auto winSelf = root / "Uninstaller.exe" / "bin" / "Uninstaller.exe";
        const auto win = installationLayout(DesktopPlatform::Windows, winSelf);
        if (!win.ok || win.productRoot != root || win.selfPackage != root / "Uninstaller.exe" ||
            win.societyExecutable != root / "Society.exe" / "bin" / "Society.exe" || win.packages.size() != 3)
            throw std::runtime_error("Windows product layout is incorrect");
        const auto linuxSelf = root / "Uninstaller" / "bin" / "Uninstaller";
        if (!installationLayout(DesktopPlatform::Linux, linuxSelf).ok)
            throw std::runtime_error("Linux product layout is incorrect");
        if (installationLayout(DesktopPlatform::MacOS, root / "Uninstaller").ok ||
            installationLayout(DesktopPlatform::Linux, root / "Other" / "bin" / "Uninstaller").ok ||
            installationLayout(DesktopPlatform::Windows, fs::path("relative") / "Uninstaller.exe").ok)
            throw std::runtime_error("An unrelated application path was accepted");
        std::cout << "UNINSTALL_INSTALLATION_OK\n";
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
