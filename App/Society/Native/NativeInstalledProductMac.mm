#include "NativeInstalledProduct.h"

#include <QFileInfo>
#include <QRegularExpression>
#import <AppKit/AppKit.h>

NativeInstalledProduct inspectNativeInstalledProduct(const QString &path, const QString &bundleId) {
    @autoreleasepool {
        const QFileInfo file(path);
        if (!file.isDir() || file.isSymLink() || file.canonicalFilePath() != file.absoluteFilePath()) return {};
        NSString *nativePath = [NSString stringWithUTF8String:path.toUtf8().constData()];
        NSString *expected = [NSString stringWithUTF8String:bundleId.toUtf8().constData()];
        // Read the plist afresh: NSBundle may retain information from an older
        // bundle after the user completes an update in the system installer.
        NSString *plistPath = [nativePath stringByAppendingPathComponent:@"Contents/Info.plist"];
        NSData *data = [NSData dataWithContentsOfFile:plistPath];
        id plist = data ? [NSPropertyListSerialization propertyListWithData:data options:NSPropertyListImmutable
                                                                     format:nullptr error:nullptr] : nil;
        if (![plist isKindOfClass:[NSDictionary class]]) return {};
        id identifier = plist[@"CFBundleIdentifier"];
        if (![identifier isKindOfClass:[NSString class]] || ![identifier isEqualToString:expected]) return {};
        id value = plist[@"CFBundleShortVersionString"];
        if (![value isKindOfClass:[NSString class]]) return {};
        const auto version = QString::fromUtf8([(NSString *)value UTF8String]);
        const QRegularExpression pattern(QStringLiteral("^(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)$"));
        if (!pattern.match(version).hasMatch()) return {};
        return {version, [NSRunningApplication runningApplicationsWithBundleIdentifier:expected].count != 0};
    }
}
