#pragma once
#include <vulkan/vulkan.h>

// pPlatformContext of tknCreateGfxPtr in the Vulkan implementation, only read during that call.
// The host creates the instance (Vulkan 1.2 or later) and the surface, and destroys them after tknDestroyGfxPtr.
// width/height: the drawable size until the first tknBeginFramePtr
typedef struct TknVulkanPlatformContext
{
    VkInstance vkInstance;
    VkSurfaceKHR vkSurface;
    uint32_t width;
    uint32_t height;
} TknVulkanPlatformContext;
