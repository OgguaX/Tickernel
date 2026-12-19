#import <MetalKit/MetalKit.h>
#import "EngineBinding.h"

// Drives the engine once per display frame; its CAMetalLayer is the Vulkan surface. It passes its keyboard, mouse and
// text input (through the IME while Lua takes text) to the engine.
@interface AppView : MTKView <MTKViewDelegate, NSTextInputClient>

@property(nonatomic, strong) EngineBinding *pEngineBinding;
@property(nonatomic, assign) CFTimeInterval startTime;

@end
