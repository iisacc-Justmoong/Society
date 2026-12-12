#include "UninstallInstallation.h"
#include "Shared/SocietyPathComparison.h"

namespace society::uninstall {
namespace {
namespace fs = std::filesystem;
bool sameName(const fs::path &actual, const fs::path &expected) {
    return pathPrefix(actual, expected) && pathPrefix(expected, actual);
}
}

InstallationLayoutResult installationLayout(DesktopPlatform platform, const fs::path &self, std::string_view macBundleName) {
    InstallationLayoutResult result;
    if (!self.is_absolute() || self.lexically_normal() != self || self == self.root_path() ||
        self.native().find(fs::path::value_type{}) != fs::path::string_type::npos) {
        result.error = "The uninstaller executable path is invalid."; return result;
    }
    if (platform == DesktopPlatform::MacOS) {
        if (macBundleName != "Society.app" && macBundleName != "iisacc Society.app") {
            result.error = "The Society application bundle name is invalid."; return result;
        }
        const auto macos = self.parent_path();
        const auto contents = macos.parent_path();
        const auto bundle = contents.parent_path();
        if (!sameName(self.filename(), "Uninstaller") || !sameName(macos.filename(), "MacOS") ||
            !sameName(contents.filename(), "Contents") || !sameName(bundle.filename(), "Uninstaller.app")) {
            result.error = "The uninstaller is not in a Society application bundle."; return result;
        }
        result.productRoot = bundle.parent_path();
        result.selfPackage = bundle;
        const auto society = result.productRoot / std::string(macBundleName);
        const auto daemon = result.productRoot / "Daemon.app";
        result.societyExecutable = society / "Contents" / "MacOS" / "Society";
        result.processExecutables = {result.societyExecutable, society / "Contents" / "MacOS" / "SocietyDaemon",
            society / "Contents" / "MacOS" / "SocietyContainerDaemon", daemon / "Contents" / "MacOS" / "Daemon"};
        result.packages = {society, daemon, bundle};
    } else {
        const bool windows = platform == DesktopPlatform::Windows;
        const fs::path uninstaller = windows ? "Uninstaller.exe" : "Uninstaller";
        const fs::path society = windows ? "Society.exe" : "Society";
        const fs::path daemon = windows ? "Daemon.exe" : "Daemon";
        const auto bin = self.parent_path();
        const auto package = bin.parent_path();
        if (!sameName(self.filename(), uninstaller) || !sameName(bin.filename(), "bin") ||
            !sameName(package.filename(), uninstaller)) {
            result.error = "The uninstaller is not in a Society runtime package."; return result;
        }
        result.productRoot = package.parent_path();
        result.selfPackage = package;
        result.societyExecutable = result.productRoot / society / "bin" / society;
        result.processExecutables = {result.societyExecutable, result.productRoot / daemon / "bin" / daemon,
            result.productRoot / society / "bin" / (windows ? "SocietyDaemon.exe" : "SocietyDaemon"),
            result.productRoot / society / "bin" / (windows ? "SocietyContainerDaemon.exe" : "SocietyContainerDaemon")};
        result.packages = {result.productRoot / society, result.productRoot / daemon, package};
    }
    if (result.productRoot.empty() || result.productRoot == result.productRoot.root_path()) {
        result.error = "The product directory cannot be a filesystem root."; return result;
    }
    result.ok = true;
    return result;
}

} // namespace society::uninstall
