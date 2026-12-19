#include "tknGfxInternal.h"

// Host-visible buffers are mapped for their whole life; device-local ones are written by uploads (tknWriteBuffer)
void tknCreateBuffer(TknGfx *pGfx, TknBuffer *pTknBuffer, VkDeviceSize capacity, VkBufferUsageFlags vkBufferUsageFlags, bool hostVisible)
{
    pTknBuffer->capacity = capacity;
    VkBufferCreateInfo vkBufferCreateInfo = {
        .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .size = capacity,
        .usage = hostVisible ? vkBufferUsageFlags : VK_BUFFER_USAGE_TRANSFER_DST_BIT | vkBufferUsageFlags,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
    };
    tknAssertVkResult(vkCreateBuffer(pGfx->vkDevice, &vkBufferCreateInfo, NULL, &pTknBuffer->vkBuffer));
    VkMemoryRequirements memoryRequirements;
    vkGetBufferMemoryRequirements(pGfx->vkDevice, pTknBuffer->vkBuffer, &memoryRequirements);
    VkMemoryPropertyFlags vkMemoryPropertyFlags = hostVisible ? VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT : VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    VkMemoryAllocateInfo vkMemoryAllocateInfo = {
        .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize = memoryRequirements.size,
        .memoryTypeIndex = tknGetMemoryTypeIndex(pGfx, memoryRequirements.memoryTypeBits, vkMemoryPropertyFlags),
    };
    tknAssertVkResult(vkAllocateMemory(pGfx->vkDevice, &vkMemoryAllocateInfo, NULL, &pTknBuffer->vkDeviceMemory));
    tknAssertVkResult(vkBindBufferMemory(pGfx->vkDevice, pTknBuffer->vkBuffer, pTknBuffer->vkDeviceMemory, 0));
    if (hostVisible)
    {
        tknAssertVkResult(vkMapMemory(pGfx->vkDevice, pTknBuffer->vkDeviceMemory, 0, capacity, 0, &pTknBuffer->pMappedData));
    }
}

// Replaces the buffer by an empty one of at least size bytes and twice its capacity: draws and uploads recorded before
// keep the old one, which stays mapped until it is destroyed once no submitted work can use it (tknDestroyRetiredBuffers).
void tknGrowBuffer(TknGfx *pGfx, TknBuffer *pTknBuffer, VkBufferUsageFlags vkBufferUsageFlags, bool hostVisible, VkDeviceSize size)
{
    if (VK_NULL_HANDLE != pTknBuffer->vkBuffer)
    {
        tknAddToDynamicArray(&pGfx->retiredBufferArray, pTknBuffer);
    }
    tknCreateBuffer(pGfx, pTknBuffer, size > pTknBuffer->capacity * 2 ? size : pTknBuffer->capacity * 2, vkBufferUsageFlags, hostVisible);
}

// WebGPU's writeBuffer into a device-local buffer, which grows to fit: the data is seen by the work submitted after
// this call, the frame being recorded included, as the copy is an upload (tknGetUploadCommandBuffer)
void tknWriteBuffer(TknGfx *pGfx, TknBuffer *pTknBuffer, VkBufferUsageFlags vkBufferUsageFlags, const void *data, VkDeviceSize size)
{
    if (0 == size)
    {
        return;
    }
    if (size > pTknBuffer->capacity)
    {
        tknGrowBuffer(pGfx, pTknBuffer, vkBufferUsageFlags, false, size);
    }
    VkDeviceSize stagingOffset;
    memcpy(tknAllocateStaging(pGfx, size, &stagingOffset), data, (size_t)size);
    VkCommandBuffer vkCommandBuffer = tknGetUploadCommandBuffer(pGfx);
    // After the uploads recorded before, which may write the same buffer
    VkMemoryBarrier vkMemoryBarrier = {
        .sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
        .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
        .dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
    };
    vkCmdPipelineBarrier(vkCommandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &vkMemoryBarrier, 0, NULL, 0, NULL);
    VkBufferCopy vkBufferCopy = {
        .srcOffset = stagingOffset,
        .size = size,
    };
    vkCmdCopyBuffer(vkCommandBuffer, pGfx->stagingBuffer.vkBuffer, pTknBuffer->vkBuffer, 1, &vkBufferCopy);
}

// size bytes of the staging buffer for an upload, at *pOffset: a multiple of 16, as copies to block-compressed textures
// need. The staging buffer grows when full: the uploads recorded keep reading the one it replaces (tknGrowBuffer).
void *tknAllocateStaging(TknGfx *pGfx, VkDeviceSize size, VkDeviceSize *pOffset)
{
    VkDeviceSize offset = (pGfx->stagingOffset + 15) & ~(VkDeviceSize)15;
    if (offset + size > pGfx->stagingBuffer.capacity)
    {
        tknGrowBuffer(pGfx, &pGfx->stagingBuffer, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true, size);
        offset = 0;
    }
    pGfx->stagingOffset = offset + size;
    *pOffset = offset;
    return (uint8_t *)pGfx->stagingBuffer.pMappedData + offset;
}

// No submitted frame may use the buffer any more
void tknDestroyBuffer(TknGfx *pGfx, TknBuffer *pTknBuffer)
{
    vkDestroyBuffer(pGfx->vkDevice, pTknBuffer->vkBuffer, NULL);
    vkFreeMemory(pGfx->vkDevice, pTknBuffer->vkDeviceMemory, NULL);
}

// Called once the submitted work is done and before more is recorded: none can use a retired buffer then
void tknDestroyRetiredBuffers(TknGfx *pGfx)
{
    for (uint32_t retiredBufferIndex = 0; retiredBufferIndex < pGfx->retiredBufferArray.count; retiredBufferIndex++)
    {
        tknDestroyBuffer(pGfx, tknGetFromDynamicArray(&pGfx->retiredBufferArray, retiredBufferIndex));
    }
    tknClearDynamicArray(&pGfx->retiredBufferArray);
}
