#include "tknGfxInternal.h"

// The stages and accesses that use an image in a layout: the work a transition waits for, and the work that waits for it
static void tknGetLayoutUsage(VkImageLayout vkImageLayout, VkPipelineStageFlags *pStageFlags, VkAccessFlags *pAccessFlags)
{
    switch (vkImageLayout)
    {
    case VK_IMAGE_LAYOUT_UNDEFINED:
        // The swapchain image: its acquire semaphore is waited at the color attachment output stage
        *pStageFlags = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        *pAccessFlags = 0;
        break;
    case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL:
        *pStageFlags = VK_PIPELINE_STAGE_TRANSFER_BIT;
        *pAccessFlags = VK_ACCESS_TRANSFER_WRITE_BIT;
        break;
    case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
        *pStageFlags = VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        *pAccessFlags = VK_ACCESS_SHADER_READ_BIT;
        break;
    case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:
        *pStageFlags = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        *pAccessFlags = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        break;
    case VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL:
        *pStageFlags = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        *pAccessFlags = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        break;
    case VK_IMAGE_LAYOUT_PRESENT_SRC_KHR:
        *pStageFlags = VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
        *pAccessFlags = 0;
        break;
    default:
        tknAssert(false, "Unexpected image layout %d", vkImageLayout);
    }
}

// WebGPU tracks texture usage itself; here every layout change goes through this barrier
void tknTransitionAttachment(VkCommandBuffer vkCommandBuffer, TknAttachment *pTknAttachment, VkImageLayout newLayout)
{
    VkPipelineStageFlags srcStageFlags;
    VkAccessFlags srcAccessFlags;
    VkPipelineStageFlags dstStageFlags;
    VkAccessFlags dstAccessFlags;
    tknGetLayoutUsage(pTknAttachment->vkImageLayout, &srcStageFlags, &srcAccessFlags);
    tknGetLayoutUsage(newLayout, &dstStageFlags, &dstAccessFlags);
    VkImageMemoryBarrier vkImageMemoryBarrier = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
        .srcAccessMask = srcAccessFlags,
        .dstAccessMask = dstAccessFlags,
        .oldLayout = pTknAttachment->vkImageLayout,
        .newLayout = newLayout,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image = pTknAttachment->vkImage,
        .subresourceRange = {
            .aspectMask = pTknAttachment->vkImageAspectFlags,
            .baseMipLevel = 0,
            .levelCount = 1,
            .baseArrayLayer = 0,
            .layerCount = 1,
        },
    };
    vkCmdPipelineBarrier(vkCommandBuffer, srcStageFlags, dstStageFlags, 0, 0, NULL, 0, NULL, 1, &vkImageMemoryBarrier);
    pTknAttachment->vkImageLayout = newLayout;
}

// Creates the image, of undefined layout, and its view
static void tknCreateImage(TknGfx *pGfx, TknAttachment *pTknAttachment, VkExtent2D vkExtent, VkImageUsageFlags vkImageUsageFlags)
{
    VkImageCreateInfo vkImageCreateInfo = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
        .imageType = VK_IMAGE_TYPE_2D,
        .format = pTknAttachment->vkFormat,
        .extent = {
            .width = vkExtent.width,
            .height = vkExtent.height,
            .depth = 1,
        },
        .mipLevels = 1,
        .arrayLayers = 1,
        .samples = VK_SAMPLE_COUNT_1_BIT,
        .tiling = VK_IMAGE_TILING_OPTIMAL,
        .usage = vkImageUsageFlags,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
        .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
    };
    tknAssertVkResult(vkCreateImage(pGfx->vkDevice, &vkImageCreateInfo, NULL, &pTknAttachment->vkImage));
    VkMemoryRequirements memoryRequirements;
    vkGetImageMemoryRequirements(pGfx->vkDevice, pTknAttachment->vkImage, &memoryRequirements);
    VkMemoryAllocateInfo vkMemoryAllocateInfo = {
        .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize = memoryRequirements.size,
        .memoryTypeIndex = tknGetMemoryTypeIndex(pGfx, memoryRequirements.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT),
    };
    tknAssertVkResult(vkAllocateMemory(pGfx->vkDevice, &vkMemoryAllocateInfo, NULL, &pTknAttachment->vkDeviceMemory));
    tknAssertVkResult(vkBindImageMemory(pGfx->vkDevice, pTknAttachment->vkImage, pTknAttachment->vkDeviceMemory, 0));

    VkImageSubresourceRange subresourceRange = {
        .aspectMask = pTknAttachment->vkImageAspectFlags,
        .baseMipLevel = 0,
        .levelCount = 1,
        .baseArrayLayer = 0,
        .layerCount = 1,
    };
    VkImageViewCreateInfo vkImageViewCreateInfo = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
        .image = pTknAttachment->vkImage,
        .viewType = VK_IMAGE_VIEW_TYPE_2D,
        .format = pTknAttachment->vkFormat,
        .subresourceRange = subresourceRange,
    };
    tknAssertVkResult(vkCreateImageView(pGfx->vkDevice, &vkImageViewCreateInfo, NULL, &pTknAttachment->vkImageView));
    pTknAttachment->vkImageLayout = VK_IMAGE_LAYOUT_UNDEFINED;
}

// Creates the image, cleared to zero like a new WebGPU texture, in the layout attachments keep between render passes:
// ready to be sampled
void tknCreateAttachmentImage(TknGfx *pGfx, TknAttachment *pTknAttachment, VkExtent2D vkExtent)
{
    bool isDepth = VK_IMAGE_ASPECT_COLOR_BIT != pTknAttachment->vkImageAspectFlags; // Or stencil
    tknCreateImage(pGfx, pTknAttachment, vkExtent, (isDepth ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    VkImageSubresourceRange subresourceRange = {
        .aspectMask = pTknAttachment->vkImageAspectFlags,
        .baseMipLevel = 0,
        .levelCount = 1,
        .baseArrayLayer = 0,
        .layerCount = 1,
    };
    VkCommandBuffer vkCommandBuffer = tknBeginSingleTimeCommands(pGfx);
    tknTransitionAttachment(vkCommandBuffer, pTknAttachment, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    if (isDepth)
    {
        VkClearDepthStencilValue clearValue = {0};
        vkCmdClearDepthStencilImage(vkCommandBuffer, pTknAttachment->vkImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &clearValue, 1, &subresourceRange);
    }
    else
    {
        VkClearColorValue clearValue = {0};
        vkCmdClearColorImage(vkCommandBuffer, pTknAttachment->vkImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &clearValue, 1, &subresourceRange);
    }
    tknTransitionAttachment(vkCommandBuffer, pTknAttachment, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    tknEndSingleTimeCommands(pGfx, vkCommandBuffer);
}

void tknDestroyAttachmentImage(TknGfx *pGfx, TknAttachment *pTknAttachment)
{
    vkDestroyImageView(pGfx->vkDevice, pTknAttachment->vkImageView, NULL);
    vkDestroyImage(pGfx->vkDevice, pTknAttachment->vkImage, NULL);
    vkFreeMemory(pGfx->vkDevice, pTknAttachment->vkDeviceMemory, NULL);
}

void *tknGetSwapchainAttachmentPtr(void *pTknGfx)
{
    return &((TknGfx *)pTknGfx)->swapchainAttachment;
}

// WebGPU's stencil8, as Dawn makes it: VK_FORMAT_S8_UINT, else a depth-stencil format whose depth is left unused, as
// GPUs may lack VK_FORMAT_S8_UINT
static VkFormat tknGetStencilFormat(TknGfx *pGfx)
{
    VkFormat vkFormats[] = {VK_FORMAT_S8_UINT, VK_FORMAT_D24_UNORM_S8_UINT, VK_FORMAT_D32_SFLOAT_S8_UINT};
    for (uint32_t formatIndex = 0; formatIndex < sizeof(vkFormats) / sizeof(vkFormats[0]); formatIndex++)
    {
        VkFormatProperties vkFormatProperties;
        vkGetPhysicalDeviceFormatProperties(pGfx->vkPhysicalDevice, vkFormats[formatIndex], &vkFormatProperties);
        VkFormatFeatureFlags requiredFeatures = VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
        if (requiredFeatures == (vkFormatProperties.optimalTilingFeatures & requiredFeatures))
        {
            return vkFormats[formatIndex];
        }
    }
    tknAssert(false, "No stencil format");
    return VK_FORMAT_UNDEFINED;
}

// textureFormat is a VkFormat: VK_FORMAT_D32_SFLOAT and VK_FORMAT_S8_UINT are the depth and the stencil formats of tknGfx
void *tknCreateAttachmentPtr(void *pTknGfx, uint32_t textureFormat)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    TknAttachment *pTknAttachment = tknCalloc(1, sizeof(TknAttachment));
    switch ((VkFormat)textureFormat)
    {
    case VK_FORMAT_D32_SFLOAT:
        pTknAttachment->vkFormat = VK_FORMAT_D32_SFLOAT;
        pTknAttachment->vkImageAspectFlags = VK_IMAGE_ASPECT_DEPTH_BIT;
        break;
    case VK_FORMAT_S8_UINT:
        pTknAttachment->vkFormat = tknGetStencilFormat(pGfx);
        pTknAttachment->vkImageAspectFlags = VK_FORMAT_S8_UINT == pTknAttachment->vkFormat ? VK_IMAGE_ASPECT_STENCIL_BIT : VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;
        break;
    default:
        pTknAttachment->vkFormat = (VkFormat)textureFormat;
        pTknAttachment->vkImageAspectFlags = VK_IMAGE_ASPECT_COLOR_BIT;
    }
    pTknAttachment->bindGroupPtrHashSet = tknCreateHashSet();
    tknCreateAttachmentImage(pGfx, pTknAttachment, pGfx->vkExtent);
    tknAddToHashSet(&pGfx->attachmentPtrHashSet, pTknAttachment);
    return pTknAttachment;
}

// The bind groups that sample it sample the empty attachment from then on
static void tknDestroyAttachment(TknGfx *pGfx, TknAttachment *pTknAttachment)
{
    tknUnbindResource(pGfx, &pTknAttachment->bindGroupPtrHashSet, pTknAttachment, &pGfx->emptyAttachment);
    tknDestroyHashSet(pTknAttachment->bindGroupPtrHashSet);
    tknDestroyAttachmentImage(pGfx, pTknAttachment);
    tknFree(pTknAttachment);
}

void tknDestroyAttachmentPtr(void *pTknGfx, void *pAttachment)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    tknWaitForFrame(pGfx);
    tknRemoveFromHashSet(&pGfx->attachmentPtrHashSet, pAttachment);
    tknDestroyAttachment(pGfx, (TknAttachment *)pAttachment);
}

// The texels of a texture format come in blocks of blockSide x blockSide texels, of blockSize bytes: blocks of one
// texel but for the compressed formats
static void tknGetTexelBlock(VkFormat vkFormat, uint32_t *pBlockSide, uint32_t *pBlockSize)
{
    switch (vkFormat)
    {
    case VK_FORMAT_R8_UNORM:
        *pBlockSide = 1;
        *pBlockSize = 1;
        break;
    case VK_FORMAT_R8G8B8A8_UNORM:
        *pBlockSide = 1;
        *pBlockSize = 4;
        break;
    case VK_FORMAT_R16G16B16A16_SFLOAT:
        *pBlockSide = 1;
        *pBlockSize = 8;
        break;
    case VK_FORMAT_BC7_UNORM_BLOCK:
    case VK_FORMAT_ASTC_4x4_UNORM_BLOCK:
        *pBlockSide = 4;
        *pBlockSize = 16;
        break;
    default:
        tknAssert(false, "Format %d is not a texture format", vkFormat);
    }
}

// WebGPU's device.features: the compressed formats need texture-compression-bc or texture-compression-astc
bool tknIsTextureFormatSupported(void *pTknGfx, uint32_t textureFormat)
{
    VkPhysicalDeviceFeatures *pFeatures = &((TknGfx *)pTknGfx)->vkPhysicalDeviceFeatures;
    switch ((VkFormat)textureFormat)
    {
    case VK_FORMAT_BC7_UNORM_BLOCK:
        return pFeatures->textureCompressionBC;
    case VK_FORMAT_ASTC_4x4_UNORM_BLOCK:
        return pFeatures->textureCompressionASTC_LDR;
    default:
        return true;
    }
}

// Copies the size bytes of data, or zeros if data is NULL, to the width x height rectangle at x, y
static void tknWriteTexture(TknGfx *pGfx, TknAttachment *pTknAttachment, uint32_t x, uint32_t y, uint32_t width, uint32_t height, const void *data, uint32_t size)
{
    void *pMappedData = tknGetStagingData(pGfx, size);
    if (NULL == data)
    {
        memset(pMappedData, 0, size);
    }
    else
    {
        memcpy(pMappedData, data, size);
    }
    VkCommandBuffer vkCommandBuffer = tknBeginSingleTimeCommands(pGfx);
    tknTransitionAttachment(vkCommandBuffer, pTknAttachment, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkBufferImageCopy vkBufferImageCopy = {
        .bufferOffset = 0,
        .bufferRowLength = 0, // Rows without padding
        .bufferImageHeight = 0,
        .imageSubresource = {
            .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
            .mipLevel = 0,
            .baseArrayLayer = 0,
            .layerCount = 1,
        },
        .imageOffset = {(int32_t)x, (int32_t)y, 0},
        .imageExtent = {width, height, 1},
    };
    vkCmdCopyBufferToImage(vkCommandBuffer, pGfx->stagingBuffer.vkBuffer, pTknAttachment->vkImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &vkBufferImageCopy);
    tknTransitionAttachment(vkCommandBuffer, pTknAttachment, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    tknEndSingleTimeCommands(pGfx, vkCommandBuffer);
}

// The bytes of the blocks of a width x height rectangle, which is of whole blocks
static uint32_t tknGetTexelsSize(VkFormat vkFormat, uint32_t x, uint32_t y, uint32_t width, uint32_t height)
{
    uint32_t blockSide;
    uint32_t blockSize;
    tknGetTexelBlock(vkFormat, &blockSide, &blockSize);
    tknAssert(0 == x % blockSide && 0 == y % blockSide && 0 == width % blockSide && 0 == height % blockSide,
              "%u x %u texels at %u, %u are not whole blocks of %u x %u texels of format %d", width, height, x, y, blockSide, blockSide, vkFormat);
    return width / blockSide * (height / blockSide) * blockSize;
}

// textureFormat is a VkFormat, of color. As WebGPU's textures of usage TEXTURE_BINDING | COPY_DST, it is neither an
// attachment nor cleared: zeroed by a copy, which every format takes, as Dawn zeroes compressed textures
void *tknCreateTexturePtr(void *pTknGfx, uint32_t textureFormat, uint32_t width, uint32_t height)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    TknAttachment *pTknAttachment = tknCalloc(1, sizeof(TknAttachment));
    pTknAttachment->vkFormat = (VkFormat)textureFormat;
    pTknAttachment->vkImageAspectFlags = VK_IMAGE_ASPECT_COLOR_BIT;
    pTknAttachment->bindGroupPtrHashSet = tknCreateHashSet();
    uint32_t size = tknGetTexelsSize(pTknAttachment->vkFormat, 0, 0, width, height);
    tknCreateImage(pGfx, pTknAttachment, (VkExtent2D){width, height}, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    tknWriteTexture(pGfx, pTknAttachment, 0, 0, width, height, NULL, size);
    return pTknAttachment;
}

void tknDestroyTexturePtr(void *pTknGfx, void *pTexture)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    tknWaitForFrame(pGfx);
    tknDestroyAttachment(pGfx, (TknAttachment *)pTexture);
}

// As writeBuffer (tknWriteBuffer): a submitted frame may still sample the texture, so it is waited for first, and the
// texels are seen by the work submitted after this call
void tknUpdateTexturePtr(void *pTknGfx, void *pTexture, uint32_t x, uint32_t y, uint32_t width, uint32_t height, const void *data, uint32_t size)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    TknAttachment *pTknAttachment = (TknAttachment *)pTexture;
    uint32_t expectedSize = tknGetTexelsSize(pTknAttachment->vkFormat, x, y, width, height);
    tknAssert(size == expectedSize, "Texture update of %u bytes, %u x %u texels are %u", size, width, height, expectedSize);
    if (0 == size)
    {
        return;
    }
    tknWaitForFrame(pGfx);
    tknWriteTexture(pGfx, pTknAttachment, x, y, width, height, data, size);
}
