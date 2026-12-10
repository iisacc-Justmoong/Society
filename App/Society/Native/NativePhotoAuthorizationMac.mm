#include "NativePhotoLibrary.h"
#import <AppKit/AppKit.h>
#import <Photos/Photos.h>

namespace society::native {
void authorizeNativePhotoLibrary(std::shared_ptr<iiPhotoLibrary::PhotoLibrary>,std::function<void()> finished) {
    // PhotoKit's callback is forwarded directly: the native host does not run
    // a Qt GUI event loop, so queuing through qApp can strand the completion.
    const auto status=[PHPhotoLibrary authorizationStatusForAccessLevel:PHAccessLevelReadWrite];
    if (status==PHAuthorizationStatusDenied || status==PHAuthorizationStatusRestricted) {
        [NSWorkspace.sharedWorkspace openURL:[NSURL URLWithString:@"x-apple.systempreferences:com.apple.preference.security?Privacy_Photos"]];
        finished(); return;
    }
    [PHPhotoLibrary requestAuthorizationForAccessLevel:PHAccessLevelReadWrite
        handler:^(PHAuthorizationStatus) { finished(); }];
}
}
