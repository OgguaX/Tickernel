#include "tknGfxInternal.h"

void tknAssertVkResult(VkResult vkResult)
{
    tknAssert(VK_SUCCESS == vkResult, "Vulkan error: %d", vkResult);
}

uint32_t tknGetMemoryTypeIndex(TknGfx *pGfx, uint32_t memoryTypeBits, VkMemoryPropertyFlags vkMemoryPropertyFlags)
{
    VkPhysicalDeviceMemoryProperties *pMemoryProperties = &pGfx->vkPhysicalDeviceMemoryProperties;
    for (uint32_t memoryTypeIndex = 0; memoryTypeIndex < pMemoryProperties->memoryTypeCount; memoryTypeIndex++)
    {
        if ((memoryTypeBits & (1u << memoryTypeIndex)) &&
            (pMemoryProperties->memoryTypes[memoryTypeIndex].propertyFlags & vkMemoryPropertyFlags) == vkMemoryPropertyFlags)
        {
            return memoryTypeIndex;
        }
    }
    tknAssert(false, "No suitable memory type");
    return UINT32_MAX;
}

// The upload command buffer, begun if it is not being recorded: called any number of times, the uploads go one after the
// other into it. Uploads come before the first frame or while one is recorded: then no submitted frame executes it.
VkCommandBuffer tknGetUploadCommandBuffer(TknGfx *pGfx)
{
    if (!pGfx->uploadRecording)
    {
        VkCommandBufferBeginInfo vkCommandBufferBeginInfo = {
            .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
            .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
        };
        tknAssertVkResult(vkBeginCommandBuffer(pGfx->uploadVkCommandBuffer, &vkCommandBufferBeginInfo));
        pGfx->uploadRecording = true;
    }
    return pGfx->uploadVkCommandBuffer;
}

// Ends the uploads: what they wrote is seen by the vertex input and the shaders of the work submitted after them. The
// textures they wrote are in the sampled layout already (tknTransitionAttachment).
void tknEndUploads(TknGfx *pGfx)
{
    VkMemoryBarrier vkMemoryBarrier = {
        .sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
        .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
        .dstAccessMask = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_INDEX_READ_BIT | VK_ACCESS_SHADER_READ_BIT,
    };
    vkCmdPipelineBarrier(pGfx->uploadVkCommandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         VK_PIPELINE_STAGE_VERTEX_INPUT_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                         0, 1, &vkMemoryBarrier, 0, NULL, 0, NULL);
    tknAssertVkResult(vkEndCommandBuffer(pGfx->uploadVkCommandBuffer));
    pGfx->uploadRecording = false;
}

// Submits the uploads recorded and waits for them: before what they use is destroyed, and when no frame will submit
// them first. The staging buffer is free again then.
void tknFlushUploads(TknGfx *pGfx)
{
    if (!pGfx->uploadRecording)
    {
        return;
    }
    tknEndUploads(pGfx);
    VkSubmitInfo submitInfo = {
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
        .commandBufferCount = 1,
        .pCommandBuffers = &pGfx->uploadVkCommandBuffer,
    };
    tknAssertVkResult(vkQueueSubmit(pGfx->vkQueue, 1, &submitInfo, VK_NULL_HANDLE));
    tknAssertVkResult(vkQueueWaitIdle(pGfx->vkQueue));
    pGfx->stagingOffset = 0;
}

void tknWaitForFrame(TknGfx *pGfx)
{
    tknAssertVkResult(vkWaitForFences(pGfx->vkDevice, 1, &pGfx->frameFence, VK_TRUE, UINT64_MAX));
}

void tknWaitForGpu(TknGfx *pGfx)
{
    tknWaitForFrame(pGfx);
    tknFlushUploads(pGfx);
}

static uint32_t tknClamp(uint32_t value, uint32_t min, uint32_t max)
{
    return value < min ? min : (value > max ? max : value);
}

static bool tknHasDeviceExtension(VkPhysicalDevice vkPhysicalDevice, const char *extensionName)
{
    uint32_t extensionCount = 0;
    tknAssertVkResult(vkEnumerateDeviceExtensionProperties(vkPhysicalDevice, NULL, &extensionCount, NULL));
    VkExtensionProperties *extensionProperties = tknMalloc(sizeof(VkExtensionProperties) * extensionCount);
    tknAssertVkResult(vkEnumerateDeviceExtensionProperties(vkPhysicalDevice, NULL, &extensionCount, extensionProperties));
    bool found = false;
    for (uint32_t extensionIndex = 0; extensionIndex < extensionCount && !found; extensionIndex++)
    {
        found = 0 == strcmp(extensionProperties[extensionIndex].extensionName, extensionName);
    }
    tknFree(extensionProperties);
    return found;
}

// A queue family that can render and present, or UINT32_MAX
static uint32_t tknFindQueueFamilyIndex(TknGfx *pGfx, VkPhysicalDevice vkPhysicalDevice)
{
    uint32_t queueFamilyCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(vkPhysicalDevice, &queueFamilyCount, NULL);
    VkQueueFamilyProperties *queueFamilyProperties = tknMalloc(sizeof(VkQueueFamilyProperties) * queueFamilyCount);
    vkGetPhysicalDeviceQueueFamilyProperties(vkPhysicalDevice, &queueFamilyCount, queueFamilyProperties);
    uint32_t foundQueueFamilyIndex = UINT32_MAX;
    for (uint32_t queueFamilyIndex = 0; queueFamilyIndex < queueFamilyCount && UINT32_MAX == foundQueueFamilyIndex; queueFamilyIndex++)
    {
        VkBool32 presentSupported = VK_FALSE;
        tknAssertVkResult(vkGetPhysicalDeviceSurfaceSupportKHR(vkPhysicalDevice, queueFamilyIndex, pGfx->vkSurface, &presentSupported));
        if ((queueFamilyProperties[queueFamilyIndex].queueFlags & VK_QUEUE_GRAPHICS_BIT) && presentSupported)
        {
            foundQueueFamilyIndex = queueFamilyIndex;
        }
    }
    tknFree(queueFamilyProperties);
    return foundQueueFamilyIndex;
}

// WebGPU's getPreferredCanvasFormat: BGRA8 where the surface offers it, RGBA8 otherwise (Android). VK_FORMAT_UNDEFINED if neither.
static VkFormat tknChooseSwapchainFormat(TknGfx *pGfx, VkPhysicalDevice vkPhysicalDevice)
{
    uint32_t surfaceFormatCount = 0;
    tknAssertVkResult(vkGetPhysicalDeviceSurfaceFormatsKHR(vkPhysicalDevice, pGfx->vkSurface, &surfaceFormatCount, NULL));
    VkSurfaceFormatKHR *surfaceFormats = tknMalloc(sizeof(VkSurfaceFormatKHR) * surfaceFormatCount);
    tknAssertVkResult(vkGetPhysicalDeviceSurfaceFormatsKHR(vkPhysicalDevice, pGfx->vkSurface, &surfaceFormatCount, surfaceFormats));
    VkFormat chosenFormat = VK_FORMAT_UNDEFINED;
    for (uint32_t surfaceFormatIndex = 0; surfaceFormatIndex < surfaceFormatCount; surfaceFormatIndex++)
    {
        VkSurfaceFormatKHR surfaceFormat = surfaceFormats[surfaceFormatIndex];
        if (VK_COLOR_SPACE_SRGB_NONLINEAR_KHR != surfaceFormat.colorSpace)
        {
            continue;
        }
        if (VK_FORMAT_B8G8R8A8_UNORM == surfaceFormat.format)
        {
            chosenFormat = VK_FORMAT_B8G8R8A8_UNORM;
        }
        else if (VK_FORMAT_R8G8B8A8_UNORM == surfaceFormat.format && VK_FORMAT_UNDEFINED == chosenFormat)
        {
            chosenFormat = VK_FORMAT_R8G8B8A8_UNORM;
        }
    }
    tknFree(surfaceFormats);
    return chosenFormat;
}

static void tknPickPhysicalDevice(TknGfx *pGfx)
{
    uint32_t physicalDeviceCount = 0;
    tknAssertVkResult(vkEnumeratePhysicalDevices(pGfx->vkInstance, &physicalDeviceCount, NULL));
    VkPhysicalDevice *physicalDevices = tknMalloc(sizeof(VkPhysicalDevice) * physicalDeviceCount);
    tknAssertVkResult(vkEnumeratePhysicalDevices(pGfx->vkInstance, &physicalDeviceCount, physicalDevices));
    int maxScore = -1;
    for (uint32_t physicalDeviceIndex = 0; physicalDeviceIndex < physicalDeviceCount; physicalDeviceIndex++)
    {
        VkPhysicalDevice vkPhysicalDevice = physicalDevices[physicalDeviceIndex];
        if (!tknHasDeviceExtension(vkPhysicalDevice, VK_KHR_SWAPCHAIN_EXTENSION_NAME) ||
            !tknHasDeviceExtension(vkPhysicalDevice, VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME))
        {
            continue;
        }
        uint32_t queueFamilyIndex = tknFindQueueFamilyIndex(pGfx, vkPhysicalDevice);
        VkFormat swapchainFormat = tknChooseSwapchainFormat(pGfx, vkPhysicalDevice);
        if (UINT32_MAX == queueFamilyIndex || VK_FORMAT_UNDEFINED == swapchainFormat)
        {
            continue;
        }
        // WebGPU's powerPreference 'high-performance': a discrete GPU first
        VkPhysicalDeviceProperties vkPhysicalDeviceProperties;
        vkGetPhysicalDeviceProperties(vkPhysicalDevice, &vkPhysicalDeviceProperties);
        int score = VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU == vkPhysicalDeviceProperties.deviceType     ? 2
                    : VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU == vkPhysicalDeviceProperties.deviceType ? 1
                                                                                                       : 0;
        if (score > maxScore)
        {
            maxScore = score;
            pGfx->vkPhysicalDevice = vkPhysicalDevice;
            pGfx->queueFamilyIndex = queueFamilyIndex;
            pGfx->swapchainAttachment.vkFormat = swapchainFormat;
        }
    }
    tknFree(physicalDevices);
    tknAssert(maxScore >= 0, "No GPU supports tknGfx");
    vkGetPhysicalDeviceMemoryProperties(pGfx->vkPhysicalDevice, &pGfx->vkPhysicalDeviceMemoryProperties);
}

static void tknCreateDevice(TknGfx *pGfx)
{
    float queuePriority = 1.0f;
    VkDeviceQueueCreateInfo vkDeviceQueueCreateInfo = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
        .queueFamilyIndex = pGfx->queueFamilyIndex,
        .queueCount = 1,
        .pQueuePriorities = &queuePriority,
    };
    const char *extensionNames[3] = {
        VK_KHR_SWAPCHAIN_EXTENSION_NAME,
        VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME,
    };
    uint32_t extensionCount = 2;
    // Portability implementations such as MoltenVK offer this extension, and then it must be enabled
    if (tknHasDeviceExtension(pGfx->vkPhysicalDevice, "VK_KHR_portability_subset"))
    {
        extensionNames[extensionCount++] = "VK_KHR_portability_subset";
    }
    VkPhysicalDeviceDynamicRenderingFeaturesKHR dynamicRenderingFeatures = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES_KHR,
        .dynamicRendering = VK_TRUE,
    };
    // WebGPU's texture-compression-bc and texture-compression-astc, enabled when the GPU has them: desktop GPUs have BC,
    // mobile ones ASTC, Apple's both
    VkPhysicalDeviceFeatures supportedFeatures;
    vkGetPhysicalDeviceFeatures(pGfx->vkPhysicalDevice, &supportedFeatures);
    pGfx->vkPhysicalDeviceFeatures = (VkPhysicalDeviceFeatures){
        .textureCompressionBC = supportedFeatures.textureCompressionBC,
        .textureCompressionASTC_LDR = supportedFeatures.textureCompressionASTC_LDR,
    };
    VkDeviceCreateInfo vkDeviceCreateInfo = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
        .pNext = &dynamicRenderingFeatures,
        .queueCreateInfoCount = 1,
        .pQueueCreateInfos = &vkDeviceQueueCreateInfo,
        .enabledExtensionCount = extensionCount,
        .ppEnabledExtensionNames = extensionNames,
        .pEnabledFeatures = &pGfx->vkPhysicalDeviceFeatures,
    };
    tknAssertVkResult(vkCreateDevice(pGfx->vkPhysicalDevice, &vkDeviceCreateInfo, NULL, &pGfx->vkDevice));
    vkGetDeviceQueue(pGfx->vkDevice, pGfx->queueFamilyIndex, 0, &pGfx->vkQueue);
    pGfx->vkCmdBeginRenderingKHR = (PFN_vkCmdBeginRenderingKHR)vkGetDeviceProcAddr(pGfx->vkDevice, "vkCmdBeginRenderingKHR");
    pGfx->vkCmdEndRenderingKHR = (PFN_vkCmdEndRenderingKHR)vkGetDeviceProcAddr(pGfx->vkDevice, "vkCmdEndRenderingKHR");
}

static void tknCreateSwapchain(TknGfx *pGfx, uint32_t width, uint32_t height)
{
    VkSurfaceCapabilitiesKHR vkSurfaceCapabilities;
    tknAssertVkResult(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(pGfx->vkPhysicalDevice, pGfx->vkSurface, &vkSurfaceCapabilities));
    pGfx->vkExtent.width = tknClamp(width, vkSurfaceCapabilities.minImageExtent.width, vkSurfaceCapabilities.maxImageExtent.width);
    pGfx->vkExtent.height = tknClamp(height, vkSurfaceCapabilities.minImageExtent.height, vkSurfaceCapabilities.maxImageExtent.height);
    uint32_t minImageCount = vkSurfaceCapabilities.minImageCount + 1;
    if (vkSurfaceCapabilities.maxImageCount > 0 && minImageCount > vkSurfaceCapabilities.maxImageCount)
    {
        minImageCount = vkSurfaceCapabilities.maxImageCount;
    }
    VkSwapchainCreateInfoKHR vkSwapchainCreateInfo = {
        .sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR,
        .surface = pGfx->vkSurface,
        .minImageCount = minImageCount,
        .imageFormat = pGfx->swapchainAttachment.vkFormat,
        .imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR,
        .imageExtent = pGfx->vkExtent,
        .imageArrayLayers = 1,
        .imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
        .imageSharingMode = VK_SHARING_MODE_EXCLUSIVE,
        .preTransform = vkSurfaceCapabilities.currentTransform,
        .compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR, // WebGPU's alphaMode 'opaque'
        .presentMode = VK_PRESENT_MODE_FIFO_KHR,
        .clipped = VK_TRUE,
        .oldSwapchain = VK_NULL_HANDLE,
    };
    tknAssertVkResult(vkCreateSwapchainKHR(pGfx->vkDevice, &vkSwapchainCreateInfo, NULL, &pGfx->vkSwapchain));

    tknAssertVkResult(vkGetSwapchainImagesKHR(pGfx->vkDevice, pGfx->vkSwapchain, &pGfx->swapchainImageCount, NULL));
    pGfx->swapchainImages = tknMalloc(sizeof(VkImage) * pGfx->swapchainImageCount);
    pGfx->swapchainImageViews = tknMalloc(sizeof(VkImageView) * pGfx->swapchainImageCount);
    pGfx->renderFinishedSemaphores = tknMalloc(sizeof(VkSemaphore) * pGfx->swapchainImageCount);
    tknAssertVkResult(vkGetSwapchainImagesKHR(pGfx->vkDevice, pGfx->vkSwapchain, &pGfx->swapchainImageCount, pGfx->swapchainImages));
    for (uint32_t swapchainImageIndex = 0; swapchainImageIndex < pGfx->swapchainImageCount; swapchainImageIndex++)
    {
        VkImageViewCreateInfo vkImageViewCreateInfo = {
            .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
            .image = pGfx->swapchainImages[swapchainImageIndex],
            .viewType = VK_IMAGE_VIEW_TYPE_2D,
            .format = pGfx->swapchainAttachment.vkFormat,
            .subresourceRange = {
                .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                .baseMipLevel = 0,
                .levelCount = 1,
                .baseArrayLayer = 0,
                .layerCount = 1,
            },
        };
        tknAssertVkResult(vkCreateImageView(pGfx->vkDevice, &vkImageViewCreateInfo, NULL, &pGfx->swapchainImageViews[swapchainImageIndex]));
        VkSemaphoreCreateInfo vkSemaphoreCreateInfo = {
            .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO,
        };
        tknAssertVkResult(vkCreateSemaphore(pGfx->vkDevice, &vkSemaphoreCreateInfo, NULL, &pGfx->renderFinishedSemaphores[swapchainImageIndex]));
    }
}

static void tknDestroySwapchain(TknGfx *pGfx)
{
    for (uint32_t swapchainImageIndex = 0; swapchainImageIndex < pGfx->swapchainImageCount; swapchainImageIndex++)
    {
        vkDestroyImageView(pGfx->vkDevice, pGfx->swapchainImageViews[swapchainImageIndex], NULL);
        vkDestroySemaphore(pGfx->vkDevice, pGfx->renderFinishedSemaphores[swapchainImageIndex], NULL);
    }
    tknFree(pGfx->swapchainImages);
    tknFree(pGfx->swapchainImageViews);
    tknFree(pGfx->renderFinishedSemaphores);
    vkDestroySwapchainKHR(pGfx->vkDevice, pGfx->vkSwapchain, NULL);
}

// Recreates the swapchain and every attachment at the new size, then rewrites the bind groups that pointed at the old images
static void tknResize(TknGfx *pGfx, uint32_t width, uint32_t height)
{
    // Waits for the presentations too, which still wait on the render-finished semaphores, and for the uploads, which may
    // clear an attachment about to be destroyed
    tknFlushUploads(pGfx);
    tknAssertVkResult(vkDeviceWaitIdle(pGfx->vkDevice));
    tknDestroySwapchain(pGfx);
    tknCreateSwapchain(pGfx, width, height);
    for (uint32_t attachmentNodeIndex = 0; attachmentNodeIndex < pGfx->attachmentPtrHashSet.capacity; attachmentNodeIndex++)
    {
        for (TknListNode *pAttachmentNode = pGfx->attachmentPtrHashSet.nodePtrs[attachmentNodeIndex]; NULL != pAttachmentNode; pAttachmentNode = pAttachmentNode->pNextNode)
        {
            TknAttachment *pTknAttachment = (TknAttachment *)pAttachmentNode->pointer;
            tknDestroyAttachmentImage(pGfx, pTknAttachment);
            tknCreateAttachmentImage(pGfx, pTknAttachment, pGfx->vkExtent);
        }
    }
    // Once every attachment is recreated, each bind group once: one may sample several
    TknHashSet bindGroupPtrHashSet = tknCreateHashSet();
    for (uint32_t attachmentNodeIndex = 0; attachmentNodeIndex < pGfx->attachmentPtrHashSet.capacity; attachmentNodeIndex++)
    {
        for (TknListNode *pAttachmentNode = pGfx->attachmentPtrHashSet.nodePtrs[attachmentNodeIndex]; NULL != pAttachmentNode; pAttachmentNode = pAttachmentNode->pNextNode)
        {
            TknHashSet *pBindGroupPtrHashSet = &((TknAttachment *)pAttachmentNode->pointer)->bindGroupPtrHashSet;
            for (uint32_t bindGroupNodeIndex = 0; bindGroupNodeIndex < pBindGroupPtrHashSet->capacity; bindGroupNodeIndex++)
            {
                for (TknListNode *pBindGroupNode = pBindGroupPtrHashSet->nodePtrs[bindGroupNodeIndex]; NULL != pBindGroupNode; pBindGroupNode = pBindGroupNode->pNextNode)
                {
                    tknAddToHashSet(&bindGroupPtrHashSet, pBindGroupNode->pointer);
                }
            }
        }
    }
    for (uint32_t bindGroupNodeIndex = 0; bindGroupNodeIndex < bindGroupPtrHashSet.capacity; bindGroupNodeIndex++)
    {
        for (TknListNode *pBindGroupNode = bindGroupPtrHashSet.nodePtrs[bindGroupNodeIndex]; NULL != pBindGroupNode; pBindGroupNode = pBindGroupNode->pNextNode)
        {
            tknWriteBindGroup(pGfx, (TknBindGroup *)pBindGroupNode->pointer);
        }
    }
    tknDestroyHashSet(bindGroupPtrHashSet);
    pGfx->swapchainOutOfDate = false;
}

void *tknCreateGfxPtr(void *pPlatformContext)
{
    TknVulkanPlatformContext *pVulkanPlatformContext = (TknVulkanPlatformContext *)pPlatformContext;
    TknGfx *pGfx = tknCalloc(1, sizeof(TknGfx));
    pGfx->vkInstance = pVulkanPlatformContext->vkInstance;
    pGfx->vkSurface = pVulkanPlatformContext->vkSurface;
    pGfx->swapchainAttachment.vkImageAspectFlags = VK_IMAGE_ASPECT_COLOR_BIT;
    tknPickPhysicalDevice(pGfx);
    tknCreateDevice(pGfx);

    VkCommandPoolCreateInfo vkCommandPoolCreateInfo = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
        .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
        .queueFamilyIndex = pGfx->queueFamilyIndex,
    };
    tknAssertVkResult(vkCreateCommandPool(pGfx->vkDevice, &vkCommandPoolCreateInfo, NULL, &pGfx->vkCommandPool));
    VkCommandBufferAllocateInfo vkCommandBufferAllocateInfo = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .commandPool = pGfx->vkCommandPool,
        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
        .commandBufferCount = 1,
    };
    tknAssertVkResult(vkAllocateCommandBuffers(pGfx->vkDevice, &vkCommandBufferAllocateInfo, &pGfx->vkCommandBuffer));
    tknAssertVkResult(vkAllocateCommandBuffers(pGfx->vkDevice, &vkCommandBufferAllocateInfo, &pGfx->uploadVkCommandBuffer));
    pGfx->retiredBufferArray = tknCreateDynamicArray(sizeof(TknRetiredBuffer), 8);

    VkSemaphoreCreateInfo vkSemaphoreCreateInfo = {
        .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO,
    };
    tknAssertVkResult(vkCreateSemaphore(pGfx->vkDevice, &vkSemaphoreCreateInfo, NULL, &pGfx->imageAvailableSemaphore));
    VkFenceCreateInfo vkFenceCreateInfo = {
        .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,
        .flags = VK_FENCE_CREATE_SIGNALED_BIT,
    };
    tknAssertVkResult(vkCreateFence(pGfx->vkDevice, &vkFenceCreateInfo, NULL, &pGfx->frameFence));

    tknCreateSwapchain(pGfx, pVulkanPlatformContext->width, pVulkanPlatformContext->height);

    pGfx->attachmentPtrHashSet = tknCreateHashSet();
    pGfx->pEmptyUniformBuffer = tknCreateUniformBuffer(pGfx, NULL, TKN_MAX_UNIFORM_BINDING_SIZE);
    pGfx->emptyAttachment.vkFormat = VK_FORMAT_R8G8B8A8_UNORM;
    pGfx->emptyAttachment.vkImageAspectFlags = VK_IMAGE_ASPECT_COLOR_BIT;
    pGfx->emptyAttachment.bindGroupPtrHashSet = tknCreateHashSet();
    tknCreateAttachmentImage(pGfx, &pGfx->emptyAttachment, (VkExtent2D){1, 1});
    pGfx->pEmptySampler = tknCreateSampler(pGfx, VK_FILTER_NEAREST, VK_FILTER_NEAREST, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE);
    return pGfx;
}

void tknDestroyGfxPtr(void *pTknGfx)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    tknAssertVkResult(vkDeviceWaitIdle(pGfx->vkDevice));
    tknDestroyRetiredBuffers(pGfx);
    tknDestroyDynamicArray(pGfx->retiredBufferArray);
    tknDestroyBuffer(pGfx, &pGfx->stagingBuffer);
    tknDestroyUniformBuffer(pGfx, pGfx->pEmptyUniformBuffer);
    tknDestroySampler(pGfx, pGfx->pEmptySampler);
    tknDestroyHashSet(pGfx->emptyAttachment.bindGroupPtrHashSet);
    tknDestroyAttachmentImage(pGfx, &pGfx->emptyAttachment);
    tknDestroyHashSet(pGfx->attachmentPtrHashSet);
    tknDestroySwapchain(pGfx);
    vkDestroySemaphore(pGfx->vkDevice, pGfx->imageAvailableSemaphore, NULL);
    vkDestroyFence(pGfx->vkDevice, pGfx->frameFence, NULL);
    vkDestroyCommandPool(pGfx->vkDevice, pGfx->vkCommandPool, NULL);
    vkDestroyDevice(pGfx->vkDevice, NULL);
    tknFree(pGfx);
}

void tknBeginFramePtr(void *pTknGfx, uint32_t width, uint32_t height)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    // The last frame is done, with the uploads it submitted; those recorded since, outside a frame, are done here too:
    // then no submitted work uses a retired buffer or the staging buffer
    tknWaitForGpu(pGfx);
    pGfx->stagingOffset = 0;
    tknDestroyRetiredBuffers(pGfx);
    if (pGfx->swapchainOutOfDate || width != pGfx->vkExtent.width || height != pGfx->vkExtent.height)
    {
        tknResize(pGfx, width, height);
    }
    VkResult acquireResult = vkAcquireNextImageKHR(pGfx->vkDevice, pGfx->vkSwapchain, UINT64_MAX, pGfx->imageAvailableSemaphore, VK_NULL_HANDLE, &pGfx->swapchainImageIndex);
    if (VK_ERROR_OUT_OF_DATE_KHR == acquireResult)
    {
        // No image was acquired and the semaphore stays unsignaled: recreate and acquire again
        tknResize(pGfx, width, height);
        acquireResult = vkAcquireNextImageKHR(pGfx->vkDevice, pGfx->vkSwapchain, UINT64_MAX, pGfx->imageAvailableSemaphore, VK_NULL_HANDLE, &pGfx->swapchainImageIndex);
    }
    // A suboptimal image can still be presented: the swapchain is recreated at the next frame
    pGfx->swapchainOutOfDate = VK_SUBOPTIMAL_KHR == acquireResult;
    if (!pGfx->swapchainOutOfDate)
    {
        tknAssertVkResult(acquireResult);
    }
    pGfx->swapchainAttachment.vkImage = pGfx->swapchainImages[pGfx->swapchainImageIndex];
    pGfx->swapchainAttachment.vkImageView = pGfx->swapchainImageViews[pGfx->swapchainImageIndex];
    pGfx->swapchainAttachment.vkImageLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    tknAssertVkResult(vkResetCommandBuffer(pGfx->vkCommandBuffer, 0));
    VkCommandBufferBeginInfo vkCommandBufferBeginInfo = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
    };
    tknAssertVkResult(vkBeginCommandBuffer(pGfx->vkCommandBuffer, &vkCommandBufferBeginInfo));
}

void tknEndFramePtr(void *pTknGfx)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    // If nothing drew to the swapchain image this frame, its content is undefined
    tknTransitionAttachment(pGfx->vkCommandBuffer, &pGfx->swapchainAttachment, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
    tknAssertVkResult(vkEndCommandBuffer(pGfx->vkCommandBuffer));

    // The uploads of the frame first: as WebGPU's writes, they are seen by the work submitted after them
    uint32_t commandBufferCount = 0;
    VkCommandBuffer vkCommandBuffers[2];
    if (pGfx->uploadRecording)
    {
        tknEndUploads(pGfx);
        vkCommandBuffers[commandBufferCount++] = pGfx->uploadVkCommandBuffer;
    }
    vkCommandBuffers[commandBufferCount++] = pGfx->vkCommandBuffer;
    VkSemaphore renderFinishedSemaphore = pGfx->renderFinishedSemaphores[pGfx->swapchainImageIndex];
    VkPipelineStageFlags waitDstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo submitInfo = {
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
        .waitSemaphoreCount = 1,
        .pWaitSemaphores = &pGfx->imageAvailableSemaphore,
        .pWaitDstStageMask = &waitDstStageMask,
        .commandBufferCount = commandBufferCount,
        .pCommandBuffers = vkCommandBuffers,
        .signalSemaphoreCount = 1,
        .pSignalSemaphores = &renderFinishedSemaphore,
    };
    // Reset here rather than in tknBeginFramePtr: the fence stays signaled while a frame is recorded, so waiting on it never blocks then
    tknAssertVkResult(vkResetFences(pGfx->vkDevice, 1, &pGfx->frameFence));
    tknAssertVkResult(vkQueueSubmit(pGfx->vkQueue, 1, &submitInfo, pGfx->frameFence));

    VkPresentInfoKHR presentInfo = {
        .sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
        .waitSemaphoreCount = 1,
        .pWaitSemaphores = &renderFinishedSemaphore,
        .swapchainCount = 1,
        .pSwapchains = &pGfx->vkSwapchain,
        .pImageIndices = &pGfx->swapchainImageIndex,
    };
    VkResult presentResult = vkQueuePresentKHR(pGfx->vkQueue, &presentInfo);
    if (VK_ERROR_OUT_OF_DATE_KHR == presentResult || VK_SUBOPTIMAL_KHR == presentResult)
    {
        pGfx->swapchainOutOfDate = true;
    }
    else
    {
        tknAssertVkResult(presentResult);
    }
}
