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

// Creates the image, cleared to zero like a new WebGPU texture, in the layout attachments keep between render passes:
// ready to be sampled
void tknCreateAttachmentImage(TknGfx *pGfx, TknAttachment *pTknAttachment, VkExtent2D vkExtent)
{
    bool isDepth = VK_IMAGE_ASPECT_DEPTH_BIT == pTknAttachment->vkImageAspectFlags;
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
        .usage = (isDepth ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) |
                 VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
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

    VkCommandBuffer vkCommandBuffer = tknBeginSingleTimeCommands(pGfx);
    pTknAttachment->vkImageLayout = VK_IMAGE_LAYOUT_UNDEFINED;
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

// textureFormat is a VkFormat: VK_FORMAT_D32_SFLOAT is the only depth format of tknGfx
void *tknCreateAttachmentPtr(void *pTknGfx, uint32_t textureFormat)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    TknAttachment *pTknAttachment = tknCalloc(1, sizeof(TknAttachment));
    pTknAttachment->vkFormat = (VkFormat)textureFormat;
    pTknAttachment->vkImageAspectFlags = VK_FORMAT_D32_SFLOAT == pTknAttachment->vkFormat ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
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

// textureFormat is a VkFormat, of color
void *tknCreateTexturePtr(void *pTknGfx, uint32_t textureFormat, uint32_t width, uint32_t height)
{
    TknAttachment *pTknAttachment = tknCalloc(1, sizeof(TknAttachment));
    pTknAttachment->vkFormat = (VkFormat)textureFormat;
    pTknAttachment->vkImageAspectFlags = VK_IMAGE_ASPECT_COLOR_BIT;
    pTknAttachment->bindGroupPtrHashSet = tknCreateHashSet();
    tknCreateAttachmentImage((TknGfx *)pTknGfx, pTknAttachment, (VkExtent2D){width, height});
    return pTknAttachment;
}

void tknDestroyTexturePtr(void *pTknGfx, void *pTexture)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    tknWaitForFrame(pGfx);
    tknDestroyAttachment(pGfx, (TknAttachment *)pTexture);
}

// The bytes of a texel of the color formats of tknGfx
static uint32_t tknGetTexelSize(VkFormat vkFormat)
{
    switch (vkFormat)
    {
    case VK_FORMAT_R8_UNORM:
        return 1;
    case VK_FORMAT_R8G8B8A8_UNORM:
        return 4;
    case VK_FORMAT_R16G16B16A16_SFLOAT:
        return 8;
    default:
        tknAssert(false, "No texel size for format %d", vkFormat);
        return 0;
    }
}

// As writeBuffer (tknWriteBuffer): a submitted frame may still sample the texture, so it is waited for first, and the
// texels are seen by the work submitted after this call
void tknUpdateTexturePtr(void *pTknGfx, void *pTexture, uint32_t x, uint32_t y, uint32_t width, uint32_t height, const void *data, uint32_t size)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    TknAttachment *pTknAttachment = (TknAttachment *)pTexture;
    uint32_t expectedSize = tknGetTexelSize(pTknAttachment->vkFormat) * width * height;
    tknAssert(size == expectedSize, "Texture update of %u bytes, %u x %u texels are %u", size, width, height, expectedSize);
    if (0 == size)
    {
        return;
    }
    tknWaitForFrame(pGfx);
    VkBuffer stagingVkBuffer;
    VkDeviceMemory stagingVkDeviceMemory;
    tknCreateBuffer(pGfx, size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &stagingVkBuffer, &stagingVkDeviceMemory);
    void *pMappedData;
    tknAssertVkResult(vkMapMemory(pGfx->vkDevice, stagingVkDeviceMemory, 0, size, 0, &pMappedData));
    memcpy(pMappedData, data, size);
    vkUnmapMemory(pGfx->vkDevice, stagingVkDeviceMemory);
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
    vkCmdCopyBufferToImage(vkCommandBuffer, stagingVkBuffer, pTknAttachment->vkImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &vkBufferImageCopy);
    tknTransitionAttachment(vkCommandBuffer, pTknAttachment, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    tknEndSingleTimeCommands(pGfx, vkCommandBuffer);
    vkDestroyBuffer(pGfx->vkDevice, stagingVkBuffer, NULL);
    vkFreeMemory(pGfx->vkDevice, stagingVkDeviceMemory, NULL);
}
