#import "EngineBinding.h"
#import <vulkan/vulkan.h>
#import <vulkan/vulkan_metal.h>
#import "tknGfx.h"
#import "tknLua.h"

// pPlatformContext of tknCreateGfxPtr on Vulkan, as TknVulkanPlatformContext of tknGfx/src/vulkan/tknGfxInternal.h
typedef struct TknVulkanPlatformContext
{
    VkInstance vkInstance;
    VkSurfaceKHR vkSurface;
    uint32_t width;
    uint32_t height;
} TknVulkanPlatformContext;

@implementation EngineBinding {
    VkInstance _vkInstance;
    VkSurfaceKHR _vkSurface;
#ifdef DEBUG
    VkDebugUtilsMessengerEXT _vkDebugUtilsMessenger;
#endif
    void *_pTknGfx;
}

#ifdef DEBUG
static VKAPI_ATTR VkBool32 VKAPI_CALL
debugCallback(VkDebugUtilsMessageSeverityFlagBitsEXT messageSeverity,
              VkDebugUtilsMessageTypeFlagsEXT messageType,
              const VkDebugUtilsMessengerCallbackDataEXT *pCallbackData,
              void *pUserData) {
    NSLog(@"[Vulkan Validation] %s", pCallbackData->pMessage);
    // An error aborts, as a WebGPU validation error does on the Web (tknGfx.js)
    if (messageSeverity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) {
        abort();
    }
    return VK_FALSE;
}
#endif

- (void)createVkInstance {
    VkApplicationInfo appInfo = {
        .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .pApplicationName = [AppName UTF8String],
        .applicationVersion = VK_MAKE_VERSION(1, 0, 0),
        .pEngineName = "Tickernel Engine",
        .engineVersion = VK_MAKE_VERSION(1, 0, 0),
        .apiVersion = VK_API_VERSION_1_3,
    };
    const char *extensions[] = {
        VK_KHR_SURFACE_EXTENSION_NAME,
        VK_EXT_METAL_SURFACE_EXTENSION_NAME,
        VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME,
#ifdef DEBUG
        VK_EXT_DEBUG_UTILS_EXTENSION_NAME,
#endif
    };
    VkInstanceCreateInfo createInfo = {
        .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
        .flags = VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR,
        .pApplicationInfo = &appInfo,
        .enabledExtensionCount = sizeof(extensions) / sizeof(extensions[0]),
        .ppEnabledExtensionNames = extensions,
    };
#ifdef DEBUG
    const char *layers[] = {
        "VK_LAYER_KHRONOS_validation",
    };
    createInfo.enabledLayerCount = sizeof(layers) / sizeof(layers[0]);
    createInfo.ppEnabledLayerNames = layers;
#endif
    if (vkCreateInstance(&createInfo, NULL, &_vkInstance) != VK_SUCCESS) {
        NSLog(@"Failed to create Vulkan instance!");
        exit(EXIT_FAILURE);
    }
#ifdef DEBUG
    VkDebugUtilsMessengerCreateInfoEXT debugCreateInfo = {
        .sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT,
        .messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
                           VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT,
        .messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
                       VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                       VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT,
        .pfnUserCallback = debugCallback,
    };
    PFN_vkCreateDebugUtilsMessengerEXT createDebugUtilsMessenger =
        (PFN_vkCreateDebugUtilsMessengerEXT)vkGetInstanceProcAddr(_vkInstance, "vkCreateDebugUtilsMessengerEXT");
    createDebugUtilsMessenger(_vkInstance, &debugCreateInfo, NULL, &_vkDebugUtilsMessenger);
#endif
}

- (void)destroyVkInstance {
#ifdef DEBUG
    PFN_vkDestroyDebugUtilsMessengerEXT destroyDebugUtilsMessenger =
        (PFN_vkDestroyDebugUtilsMessengerEXT)vkGetInstanceProcAddr(_vkInstance, "vkDestroyDebugUtilsMessengerEXT");
    destroyDebugUtilsMessenger(_vkInstance, _vkDebugUtilsMessenger, NULL);
#endif
    vkDestroyInstance(_vkInstance, NULL);
}

- (void)createVkSurface:(void *)pMetalLayer {
    VkMetalSurfaceCreateInfoEXT surfaceCreateInfo = {
        .sType = VK_STRUCTURE_TYPE_METAL_SURFACE_CREATE_INFO_EXT,
        .pLayer = (__bridge CAMetalLayer *)pMetalLayer,
    };
    if (vkCreateMetalSurfaceEXT(_vkInstance, &surfaceCreateInfo, NULL, &_vkSurface) != VK_SUCCESS) {
        NSLog(@"Failed to create Vulkan surface!");
        exit(EXIT_FAILURE);
    }
}

- (void)destroyVkSurface {
    vkDestroySurfaceKHR(_vkInstance, _vkSurface, NULL);
}

- (void)setupEngine:(uint32_t)width
             height:(uint32_t)height
       resourcePath:(NSString *)resourcePath
        pMetalLayer:(void *)pMetalLayer {
    [self createVkInstance];
    [self createVkSurface:pMetalLayer];
    TknVulkanPlatformContext platformContext = {
        .vkInstance = _vkInstance,
        .vkSurface = _vkSurface,
        .width = width,
        .height = height,
    };
    _pTknGfx = tknCreateGfxPtr(&platformContext);
    NSString *assetsPath = [resourcePath stringByAppendingPathComponent:@"assets"];
    _pTknEngine = tknCreateEnginePtr(_pTknGfx, [assetsPath UTF8String]);
}

- (void)teardownEngine {
    tknDestroyEnginePtr(_pTknEngine);
    tknDestroyGfxPtr(_pTknGfx);
    [self destroyVkSurface];
    [self destroyVkInstance];
}

- (void)updateEngine:(uint32_t)width height:(uint32_t)height time:(double)time {
    tknUpdateEnginePtr(_pTknEngine, width, height, time);
}

@end
