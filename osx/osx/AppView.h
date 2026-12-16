#import <MetalKit/MetalKit.h>
#import "EngineBinding.h"

// Drives the engine once per display frame; its CAMetalLayer is the Vulkan surface
@interface AppView : MTKView <MTKViewDelegate>

@property(nonatomic, strong) EngineBinding *pEngineBinding;
@property(nonatomic, assign) CFTimeInterval startTime;

@end
