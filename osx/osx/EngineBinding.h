#import <Cocoa/Cocoa.h>
static NSString *const AppName = @"Tickernel";

// Owns the Vulkan instance and surface, tknGfx and the Lua engine
@interface EngineBinding : NSObject

// What the input of tknLua.h goes to
@property(nonatomic, readonly) void *pTknEngine;

// pMetalLayer: the CAMetalLayer the Vulkan surface presents to
- (void)setupEngine:(uint32_t)width
             height:(uint32_t)height
       resourcePath:(NSString *)resourcePath
        pMetalLayer:(void *)pMetalLayer;

- (void)teardownEngine;

- (void)updateEngine:(uint32_t)width height:(uint32_t)height time:(double)time;

@end
