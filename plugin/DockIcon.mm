#import <AppKit/AppKit.h>

// Read this running copy's artwork even when another installed version
// has the same bundle identifier and Launch Services has cached its icon.
@interface U110DockIcon : NSObject
@end

@implementation U110DockIcon
+ (void)load {
    @autoreleasepool {
        [NSNotificationCenter.defaultCenter
            addObserverForName:NSApplicationDidFinishLaunchingNotification
                        object:nil
                         queue:nil
                    usingBlock:^(NSNotification* notification) {
            NSApplication* app = notification.object;
            NSURL* url = [NSBundle.mainBundle URLForResource:@"AppIcon" withExtension:@"icns"];
            NSImage* icon = url ? [[NSImage alloc] initWithContentsOfURL:url] : nil;
            if (icon.representations.count > 0) {
                app.applicationIconImage = icon;
                [app.dockTile display];
            }
        }];
    }
}
@end
