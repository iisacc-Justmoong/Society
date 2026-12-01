#include "UninstallPlatform.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#import <Security/Security.h>

#include <fstream>

namespace society::uninstall {
namespace {
namespace fs = std::filesystem;

QString textPath(const fs::path &path) { return QFile::decodeName(path.native().c_str()); }

bool productMarker(const fs::path &path) {
    std::error_code error;
    const auto marker = path / ".iisdkbuilder-package";
    const auto status = fs::symlink_status(marker, error);
    if (error || !fs::is_regular_file(status) || fs::is_symlink(status)) return false;
    std::ifstream input(marker, std::ios::binary);
    std::string value(128, '\0'); input.read(value.data(), value.size()); value.resize(static_cast<std::size_t>(input.gcount()));
    return input.eof() && value == "iiSDKBuilder product package\n";
}

NSString *teamForCode(SecStaticCodeRef code) {
    CFDictionaryRef raw = nullptr;
    if (SecCodeCopySigningInformation(code, kSecCSSigningInformation, &raw) != errSecSuccess || !raw) return nil;
    NSDictionary *info = CFBridgingRelease(raw);
    return info[(__bridge id)kSecCodeInfoTeamIdentifier];
}

bool validBundle(const fs::path &path, NSString *identifier, NSString *ownTeam, bool markedProduct) {
    const auto string = textPath(path);
    const QFileInfo info(string);
    if (info.isSymLink() || info.isJunction()) return false;
    if (!info.exists()) return true;
    if (!info.isDir()) return false;
    NSURL *url = [NSURL fileURLWithPath:string.toNSString() isDirectory:YES];
    NSBundle *bundle = [NSBundle bundleWithURL:url];
    if (!bundle || ![bundle.bundleIdentifier isEqualToString:identifier]) return false;
    SecStaticCodeRef code = nullptr;
    if (SecStaticCodeCreateWithPath((__bridge CFURLRef)url, kSecCSDefaultFlags, &code) != errSecSuccess || !code) return false;
    const auto valid = SecStaticCodeCheckValidity(code, kSecCSStrictValidate, nullptr) == errSecSuccess;
    NSString *team = teamForCode(code);
    const bool trusted = markedProduct || (ownTeam.length && team.length && [ownTeam isEqualToString:team]);
    CFRelease(code);
    return valid && trusted;
}
}

UninstallStepResult validateSocietyInstallation(const InstallationLayoutResult &layout) {
    if (!layout.ok || layout.packages.size() != 3) return {false, "The Society installation layout is invalid."};
    if (!QFileInfo::exists(textPath(layout.selfPackage))) return {false, "The uninstaller bundle is unavailable."};
    @autoreleasepool {
        SecCodeRef self = nullptr;
        if (SecCodeCopySelf(kSecCSDefaultFlags, &self) != errSecSuccess || !self)
            return {false, "The uninstaller signature is unavailable."};
        NSString *team = teamForCode(self);
        CFRelease(self);
        const bool marked = productMarker(layout.productRoot);
        if (!validBundle(layout.packages[0], @"com.iisacc.society", team, marked) ||
            !validBundle(layout.packages[1], @"com.iisacc.society.daemon", team, marked) ||
            !validBundle(layout.packages[2], @"com.iisacc.society.uninstaller", team, marked))
            return {false, "A Society application bundle has an unexpected identity or signature."};
    }
    return {true, {}};
}

UninstallStepResult disableSocietyServices(const InstallationLayoutResult &layout) {
    const auto valid = validateSocietyInstallation(layout);
    if (!valid.ok) return valid;
    if (!QFileInfo::exists(textPath(layout.societyExecutable)))
        return {false, "Society is missing, so its background services cannot be unregistered safely."};
    for (const auto *option : {"--daemon-service", "--container-monitor-service"}) {
        QProcess process;
        process.setProgram(textPath(layout.societyExecutable));
        process.setArguments({QString::fromLatin1(option), QStringLiteral("unregister")});
        process.start();
        if (!process.waitForStarted(5000) || !process.waitForFinished(15000) ||
            process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
            return {false, "A Society background service could not be unregistered."};
        const auto bytes = process.readAllStandardOutput();
        if (bytes.size() > 65536) return {false, "The service registration response is too large."};
        QJsonParseError error;
        const auto document = QJsonDocument::fromJson(bytes, &error);
        const auto value = document.object();
        if (error.error != QJsonParseError::NoError || !document.isObject() ||
            !value.value("ok").toBool() || value.value("status").toString() != QStringLiteral("not-registered"))
            return {false, "A Society background service remains registered or its status is unknown."};
    }
    return {true, {}};
}

UninstallStepResult stopLegacySocietyProcess(std::uint64_t pid, bool mainApp) {
    if (pid <= 1 || !mainApp) return {false, "Stop the older Society background process and retry."};
    @autoreleasepool {
        NSRunningApplication *application = [NSRunningApplication runningApplicationWithProcessIdentifier:static_cast<pid_t>(pid)];
        if (!application || ![application terminate]) return {false, "Close the older Society application and retry."};
    }
    return {true, {}};
}

} // namespace society::uninstall
