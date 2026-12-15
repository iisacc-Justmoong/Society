#include "NativeFileOpen.h"
#include "Society/Files/IosFileAccess.h"
#include <QString>
#import <UIKit/UIKit.h>

namespace society::native {
namespace {
/// Locate the currently foregrounded Society window without retaining it.
/// UIKit presentation and all returned controllers belong to the main thread.
UIViewController *presenter()
{
    UIWindow *window=nil;
    for (UIScene *scene in UIApplication.sharedApplication.connectedScenes) {
        if (![scene isKindOfClass:UIWindowScene.class] ||
            (scene.activationState!=UISceneActivationStateForegroundActive &&
             scene.activationState!=UISceneActivationStateForegroundInactive)) continue;
        for (UIWindow *candidate in ((UIWindowScene *)scene).windows)
            if (candidate.isKeyWindow) { window=candidate; break; }
        if (window) break;
    }
    UIViewController *controller=window.rootViewController;
    while (controller.presentedViewController) controller=controller.presentedViewController;
    return controller;
}

/// Convert only an existing absolute file path supplied by the verified
/// storage backend. No network request or account data is used by the sheet.
NSURL *fileUrl(const std::string &value)
{
    if (value.empty() || value.find('\0')!=std::string::npos) return nil;
    NSString *path=[[NSString alloc] initWithBytes:value.data() length:value.size() encoding:NSUTF8StringEncoding];
    if (!path || !path.isAbsolutePath) return nil;
    BOOL directory=NO;
    if (![NSFileManager.defaultManager fileExistsAtPath:path isDirectory:&directory] || directory) return nil;
    return [NSURL fileURLWithPath:path isDirectory:NO];
}
}

std::optional<std::string> shareNativeFiles(const std::vector<std::string> &paths)
{
    @autoreleasepool {
        if (![NSThread isMainThread]) return "Files must be shared from the application thread";
        if (paths.empty() || paths.size()>128) return "Choose files to share";
        NSMutableArray<NSURL *> *urls=[NSMutableArray arrayWithCapacity:paths.size()];
        for (const auto &path:paths) {
            NSURL *url=fileUrl(path);
            if (!url) return "The file path is invalid or unavailable";
            [urls addObject:url];
        }
        UIViewController *controller=presenter();
        if (!controller || !controller.view.window) return "Open the Storage window to share files";
        UIActivityViewController *sheet=[[UIActivityViewController alloc] initWithActivityItems:urls applicationActivities:nil];
        if (sheet.popoverPresentationController) {
            sheet.popoverPresentationController.sourceView=controller.view;
            const auto bounds=controller.view.bounds;
            sheet.popoverPresentationController.sourceRect=CGRectMake(CGRectGetMidX(bounds),CGRectGetMidY(bounds),1,1);
        }
        [controller presentViewController:sheet animated:YES completion:nil];
        return {};
    }
}

std::optional<std::string> openNativeFile(const std::string &path)
{
    @autoreleasepool {
        if (![NSThread isMainThread]) return "The file must be opened from the application thread";
        if (!fileUrl(path)) return "The file path is invalid or unavailable";
        if (previewIosFile(QString::fromUtf8(path.data(),qsizetype(path.size())))) return {};
        return shareNativeFiles({path});
    }
}

std::optional<std::string> revealNativeFile(const std::string &)
{
    return "Showing this file in the system file manager is not available on this platform";
}
}
