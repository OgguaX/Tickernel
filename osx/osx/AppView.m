#import "AppView.h"
#import <Carbon/Carbon.h>
#import "tknLua.h"

// The macOS virtual key codes of the keys of input.lua's keyCode, and their codes there
static const struct {
    unsigned short macKeyCode;
    uint32_t keyCode;
} keyCodes[] = {
    {kVK_ANSI_A, 0}, {kVK_ANSI_B, 1}, {kVK_ANSI_C, 2}, {kVK_ANSI_D, 3}, {kVK_ANSI_E, 4}, {kVK_ANSI_F, 5},
    {kVK_ANSI_G, 6}, {kVK_ANSI_H, 7}, {kVK_ANSI_I, 8}, {kVK_ANSI_J, 9}, {kVK_ANSI_K, 10}, {kVK_ANSI_L, 11},
    {kVK_ANSI_M, 12}, {kVK_ANSI_N, 13}, {kVK_ANSI_O, 14}, {kVK_ANSI_P, 15}, {kVK_ANSI_Q, 16}, {kVK_ANSI_R, 17},
    {kVK_ANSI_S, 18}, {kVK_ANSI_T, 19}, {kVK_ANSI_U, 20}, {kVK_ANSI_V, 21}, {kVK_ANSI_W, 22}, {kVK_ANSI_X, 23},
    {kVK_ANSI_Y, 24}, {kVK_ANSI_Z, 25},
    {kVK_ANSI_0, 26}, {kVK_ANSI_1, 27}, {kVK_ANSI_2, 28}, {kVK_ANSI_3, 29}, {kVK_ANSI_4, 30},
    {kVK_ANSI_5, 31}, {kVK_ANSI_6, 32}, {kVK_ANSI_7, 33}, {kVK_ANSI_8, 34}, {kVK_ANSI_9, 35},
    {kVK_Return, 36}, {kVK_Escape, 37}, {kVK_Delete, 38}, {kVK_Tab, 39}, {kVK_Space, 40},
    {kVK_ANSI_Minus, 41}, {kVK_ANSI_Equal, 42}, {kVK_ANSI_LeftBracket, 43}, {kVK_ANSI_RightBracket, 44},
    {kVK_ANSI_Backslash, 45}, {kVK_ANSI_Semicolon, 46}, {kVK_ANSI_Quote, 47}, {kVK_ANSI_Grave, 48},
    {kVK_ANSI_Comma, 49}, {kVK_ANSI_Period, 50}, {kVK_ANSI_Slash, 51}, {kVK_CapsLock, 52},
    {kVK_F1, 53}, {kVK_F2, 54}, {kVK_F3, 55}, {kVK_F4, 56}, {kVK_F5, 57}, {kVK_F6, 58},
    {kVK_F7, 59}, {kVK_F8, 60}, {kVK_F9, 61}, {kVK_F10, 62}, {kVK_F11, 63}, {kVK_F12, 64},
    {kVK_Help, 68}, {kVK_Home, 69}, {kVK_PageUp, 70}, {kVK_ForwardDelete, 71}, {kVK_End, 72}, {kVK_PageDown, 73},
    {kVK_RightArrow, 74}, {kVK_LeftArrow, 75}, {kVK_DownArrow, 76}, {kVK_UpArrow, 77}, {kVK_ANSI_KeypadClear, 78},
    {kVK_ANSI_Keypad0, 79}, {kVK_ANSI_Keypad1, 80}, {kVK_ANSI_Keypad2, 81}, {kVK_ANSI_Keypad3, 82},
    {kVK_ANSI_Keypad4, 83}, {kVK_ANSI_Keypad5, 84}, {kVK_ANSI_Keypad6, 85}, {kVK_ANSI_Keypad7, 86},
    {kVK_ANSI_Keypad8, 87}, {kVK_ANSI_Keypad9, 88}, {kVK_ANSI_KeypadDivide, 89}, {kVK_ANSI_KeypadMultiply, 90},
    {kVK_ANSI_KeypadMinus, 91}, {kVK_ANSI_KeypadPlus, 92}, {kVK_ANSI_KeypadEnter, 93}, {kVK_ANSI_KeypadDecimal, 94},
};

@implementation AppView

- (instancetype)initWithFrame:(CGRect)frameRect device:(id<MTLDevice>)device {
    self = [super initWithFrame:frameRect device:device];
    self.delegate = self;
    self.autoResizeDrawable = YES;
    self.preferredFramesPerSecond = 120;
    [self addTrackingArea:[[NSTrackingArea alloc] initWithRect:self.bounds
                                                       options:NSTrackingMouseMoved | NSTrackingActiveInKeyWindow | NSTrackingInVisibleRect
                                                         owner:self
                                                      userInfo:nil]];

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

#pragma mark - Input

- (BOOL)acceptsFirstResponder {
    return YES;
}

- (void)viewDidMoveToWindow {
    [super viewDidMoveToWindow];
    [self.window makeFirstResponder:self];
}

// input.lua's mousePositionNDC: from -1 at the left and top to 1 at the right and bottom
- (void)setMousePosition:(NSEvent *)event {
    NSPoint point = [self convertPoint:event.locationInWindow fromView:nil];
    NSRect bounds = self.bounds;
    tknSetEngineMousePosition(self.pEngineBinding.pTknEngine,
                              (float)(point.x / bounds.size.width * 2.0 - 1.0),
                              (float)((1.0 - point.y / bounds.size.height) * 2.0 - 1.0));
}

// NSEvent's buttonNumber is input.lua's mouseCode: left, right, middle, back, forward
- (void)setMouseState:(NSEvent *)event isDown:(bool)isDown {
    [self setMousePosition:event];
    tknSetEngineMouseState(self.pEngineBinding.pTknEngine, (uint32_t)event.buttonNumber, isDown);
}

- (void)mouseMoved:(NSEvent *)event {
    [self setMousePosition:event];
}

- (void)mouseDragged:(NSEvent *)event {
    [self setMousePosition:event];
}

- (void)rightMouseDragged:(NSEvent *)event {
    [self setMousePosition:event];
}

- (void)otherMouseDragged:(NSEvent *)event {
    [self setMousePosition:event];
}

- (void)mouseDown:(NSEvent *)event {
    [self setMouseState:event isDown:true];
}

- (void)mouseUp:(NSEvent *)event {
    [self setMouseState:event isDown:false];
}

- (void)rightMouseDown:(NSEvent *)event {
    [self setMouseState:event isDown:true];
}

- (void)rightMouseUp:(NSEvent *)event {
    [self setMouseState:event isDown:false];
}

- (void)otherMouseDown:(NSEvent *)event {
    [self setMouseState:event isDown:true];
}

- (void)otherMouseUp:(NSEvent *)event {
    [self setMouseState:event isDown:false];
}

- (void)scrollWheel:(NSEvent *)event {
    tknAddEngineScrollingDelta(self.pEngineBinding.pTknEngine, (float)event.scrollingDeltaX, (float)event.scrollingDeltaY);
}

- (void)setKeyState:(NSEvent *)event isDown:(bool)isDown {
    for (size_t index = 0; index < sizeof(keyCodes) / sizeof(keyCodes[0]); index++) {
        if (keyCodes[index].macKeyCode == event.keyCode) {
            tknSetEngineKeyState(self.pEngineBinding.pTknEngine, keyCodes[index].keyCode, isDown);
            return;
        }
    }
}

// The IME composes the text from the keys only while Lua takes text: insertText:replacementRange: receives it
- (void)keyDown:(NSEvent *)event {
    [self setKeyState:event isDown:true];
    if (tknIsEngineImeEnabled(self.pEngineBinding.pTknEngine)) {
        [self interpretKeyEvents:@[ event ]];
    }
}

- (void)keyUp:(NSEvent *)event {
    [self setKeyState:event isDown:false];
}

#pragma mark - NSTextInputClient

- (void)insertText:(id)string replacementRange:(NSRange)replacementRange {
    NSString *text = [string isKindOfClass:[NSAttributedString class]] ? [(NSAttributedString *)string string] : (NSString *)string;
    tknAddEngineInputText(self.pEngineBinding.pTknEngine, text.UTF8String);
}

// The text being composed is shown by the IME's own window: Lua only receives what is committed
- (void)setMarkedText:(id)string selectedRange:(NSRange)selectedRange replacementRange:(NSRange)replacementRange {
}

- (void)unmarkText {
}

- (BOOL)hasMarkedText {
    return NO;
}

- (NSRange)markedRange {
    return NSMakeRange(NSNotFound, 0);
}

- (NSRange)selectedRange {
    return NSMakeRange(0, 0);
}

- (nullable NSAttributedString *)attributedSubstringForProposedRange:(NSRange)range actualRange:(nullable NSRangePointer)actualRange {
    return nil;
}

- (NSArray<NSAttributedStringKey> *)validAttributesForMarkedText {
    return @[];
}

// The IME's window shows at the middle of the view
- (NSRect)firstRectForCharacterRange:(NSRange)range actualRange:(nullable NSRangePointer)actualRange {
    NSPoint center = NSMakePoint(NSMidX(self.bounds), NSMidY(self.bounds));
    NSPoint windowPoint = [self convertPoint:center toView:nil];
    return [self.window convertRectToScreen:NSMakeRect(windowPoint.x, windowPoint.y, 0, 16)];
}

- (NSUInteger)characterIndexForPoint:(NSPoint)point {
    return 0;
}

// Commands such as deleteBackward: are keys Lua reads itself
- (void)doCommandBySelector:(SEL)selector {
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
