#import "app/app_delegate.h"

#include "platform/file_system.h"

#import <AppKit/AppKit.h>

#include <unistd.h>

int main()
{
    @autoreleasepool {
        NSString* gameDirectory = [NSBundle.mainBundle.resourcePath stringByAppendingPathComponent:@"game"];
        if (chdir(gameDirectory.fileSystemRepresentation) != 0)
            return 1;
        NSString* support = NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory, NSUserDomainMask, YES).firstObject;
        beamng::files::setUserDirectory([support stringByAppendingPathComponent:@"BeamNG Techdemo"].fileSystemRepresentation);
        [NSApplication sharedApplication];
        NSApp.activationPolicy = NSApplicationActivationPolicyRegular;
        AppDelegate* delegate = [AppDelegate new];
        NSApp.delegate = delegate;
        [NSApp run];
    }
    return 0;
}
