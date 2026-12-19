#import "AppDelegate.h"

@implementation AppDelegate

- (void)applicationDidFinishLaunching:(NSNotification *)aNotification {
    self.window =
        [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 1920, 1080)
                                    styleMask:(NSWindowStyleMaskTitled |
                                               NSWindowStyleMaskResizable |
                                               NSWindowStyleMaskClosable)
                                      backing:NSBackingStoreBuffered
                                        defer:NO];
    [self.window setTitle:AppName];
    [self.window makeKeyAndOrderFront:nil];
    self.appView =
        [[AppView alloc] initWithFrame:self.window.contentView.bounds
                                device:MTLCreateSystemDefaultDevice()];
    [self.window setContentView:self.appView];
    [self.window makeFirstResponder:self.appView];
}

// Quitting and closing the window (the last one) both end here: the engine is torn down once
- (void)applicationWillTerminate:(NSNotification *)aNotification {
    self.appView.paused = YES;
    [self.appView.pEngineBinding teardownEngine];
}

- (BOOL)applicationShouldTerminateAfterLastWindowClosed:
    (NSApplication *)sender {
    return YES;
}

@end
