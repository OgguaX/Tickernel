#import "AppView.h"

@implementation AppView

- (instancetype)initWithFrame:(CGRect)frameRect device:(id<MTLDevice>)device {
    self = [super initWithFrame:frameRect device:device];
    self.delegate = self;
    self.autoResizeDrawable = YES;
    self.preferredFramesPerSecond = 120;

    self.pEngineBinding = [[EngineBinding alloc] init];
    NSString *resourcePath = [[NSBundle mainBundle] resourcePath];
    [self.pEngineBinding setupEngine:self.drawableSize.width
                              height:self.drawableSize.height
                        resourcePath:resourcePath
                         pMetalLayer:(__bridge void *)self.layer];
    self.startTime = CACurrentMediaTime();

    [[NSNotificationCenter defaultCenter]
        addObserver:self
           selector:@selector(windowWillClose:)
               name:NSWindowWillCloseNotification
             object:nil];
    return self;
}

// The size is passed to every frame: tknBeginFramePtr resizes the swapchain and the attachments when it changes
- (void)mtkView:(MTKView *)view drawableSizeWillChange:(CGSize)size {
}

- (void)drawInMTKView:(MTKView *)view {
    NSCAssert([NSThread isMainThread], @"Rendering must be on main thread!");
    [self.pEngineBinding updateEngine:view.drawableSize.width
                               height:view.drawableSize.height
                                 time:CACurrentMediaTime() - self.startTime];
}

- (void)viewDidChangeBackingProperties {
    [super viewDidChangeBackingProperties];

    NSRect backingBounds = [self convertRectToBacking:self.bounds];
    self.drawableSize = backingBounds.size;

    CGFloat backingScale = self.window.screen ? self.window.screen.backingScaleFactor : NSScreen.mainScreen.backingScaleFactor;
    self.layer.contentsScale = backingScale;
}

#pragma mark - Window

- (void)windowWillClose:(NSNotification *)notification {
    if (notification.object != self.window) {
        return;
    }
    self.paused = YES;
    [self.pEngineBinding teardownEngine];
}

@end
