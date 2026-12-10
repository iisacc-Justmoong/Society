#include "NativeFileOpen.h"
#import <AppKit/AppKit.h>

namespace society::native {
std::optional<std::string> openNativeFile(const std::string &absolutePath)
{
    @autoreleasepool {
        if (![NSThread isMainThread]) return "The file must be opened from the application thread";
        NSString *path=[NSString stringWithUTF8String:absolutePath.c_str()];
        if (!path || ![path isAbsolutePath]) return "The file path is invalid";
        if (![NSWorkspace.sharedWorkspace openURL:[NSURL fileURLWithPath:path isDirectory:NO]])
            return "The operating system could not open this file";
        return {};
    }
}
std::optional<std::string> revealNativeFile(const std::string &absolutePath)
{
    @autoreleasepool {
        if (![NSThread isMainThread]) return "The file must be revealed from the application thread";
        NSString *path=[NSString stringWithUTF8String:absolutePath.c_str()];
        if (!path || ![path isAbsolutePath]) return "The file path is invalid";
        [NSWorkspace.sharedWorkspace activateFileViewerSelectingURLs:@[[NSURL fileURLWithPath:path]]];
        return {};
    }
}
std::optional<std::string> shareNativeFiles(const std::vector<std::string> &absolutePaths)
{
    @autoreleasepool {
        if (![NSThread isMainThread]) return "Files must be shared from the application thread";
        if (absolutePaths.empty()) return "Choose files to share";
        NSMutableArray<NSURL *> *urls=[NSMutableArray arrayWithCapacity:absolutePaths.size()];
        for (const auto &absolutePath:absolutePaths) {
            NSString *path=[NSString stringWithUTF8String:absolutePath.c_str()];
            if (!path || ![path isAbsolutePath]) return "The file path is invalid";
            [urls addObject:[NSURL fileURLWithPath:path]];
        }
        NSWindow *window=NSApp.keyWindow ?: NSApp.mainWindow;
        NSView *view=window.contentView;
        if (!view) return "Open the Storage window to share files";
        // The context menu has closed; anchor the picker where it was opened.
        const NSPoint point=[view convertPoint:[window mouseLocationOutsideOfEventStream] fromView:nil];
        NSSharingServicePicker *picker=[[NSSharingServicePicker alloc] initWithItems:urls];
        [picker showRelativeToRect:NSMakeRect(point.x,point.y,1,1) ofView:view preferredEdge:NSRectEdgeMinY];
        return {};
    }
}
}
