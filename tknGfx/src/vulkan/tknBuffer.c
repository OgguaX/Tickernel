#include "tknGfxInternal.h"

static void tknCreateBuffer(TknGfx *pGfx, VkDeviceSize size, VkBufferUsageFlags vkBufferUsageFlags, VkMemoryPropertyFlags vkMemoryPropertyFlags, VkBuffer *pVkBuffer, VkDeviceMemory *pVkDeviceMemory)
{
    VkBufferCreateInfo vkBufferCreateInfo = {
        .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .size = size,
        .usage = vkBufferUsageFlags,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
    };
    tknAssertVkResult(vkCreateBuffer(pGfx->vkDevice, &vkBufferCreateInfo, NULL, pVkBuffer));
    VkMemoryRequirements memoryRequirements;
    vkGetBufferMemoryRequirements(pGfx->vkDevice, *pVkBuffer, &memoryRequirements);
    VkMemoryAllocateInfo vkMemoryAllocateInfo = {
        .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize = memoryRequirements.size,
        .memoryTypeIndex = tknGetMemoryTypeIndex(pGfx, memoryRequirements.memoryTypeBits, vkMemoryPropertyFlags),
    };
    tknAssertVkResult(vkAllocateMemory(pGfx->vkDevice, &vkMemoryAllocateInfo, NULL, pVkDeviceMemory));
    tknAssertVkResult(vkBindBufferMemory(pGfx->vkDevice, *pVkBuffer, *pVkDeviceMemory, 0));
}

// WebGPU's writeBuffer: the data is seen by the work submitted after this call, the frame being recorded included.
// A submitted frame may still read the buffer, so it is waited for first; while a frame is recorded nothing is in flight
// and the wait returns at once. Past its capacity the buffer is replaced by one at least twice as large: draws recorded
// before keep the old one, which is destroyed once no submitted frame can use it (tknDestroyRetiredBuffers).
void tknWriteBuffer(TknGfx *pGfx, TknBuffer *pTknBuffer, VkBufferUsageFlags vkBufferUsageFlags, bool hostVisible, const void *data, VkDeviceSize size)
{
    if (0 == size)
    {
        return;
    }
    if (size > pTknBuffer->capacity)
    {
        if (VK_NULL_HANDLE != pTknBuffer->vkBuffer)
        {
            TknRetiredBuffer *pTknRetiredBuffer = tknMalloc(sizeof(TknRetiredBuffer));
            *pTknRetiredBuffer = (TknRetiredBuffer){
                .vkBuffer = pTknBuffer->vkBuffer,
                .vkDeviceMemory = pTknBuffer->vkDeviceMemory,
                .pNextRetiredBuffer = pGfx->pFirstRetiredBuffer,
            };
            pGfx->pFirstRetiredBuffer = pTknRetiredBuffer;
        }
        pTknBuffer->capacity = size > pTknBuffer->capacity * 2 ? size : pTknBuffer->capacity * 2;
        if (hostVisible)
        {
            tknCreateBuffer(pGfx, pTknBuffer->capacity, vkBufferUsageFlags, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &pTknBuffer->vkBuffer, &pTknBuffer->vkDeviceMemory);
            tknAssertVkResult(vkMapMemory(pGfx->vkDevice, pTknBuffer->vkDeviceMemory, 0, pTknBuffer->capacity, 0, &pTknBuffer->pMappedData));
        }
        else
        {
            tknCreateBuffer(pGfx, pTknBuffer->capacity, VK_BUFFER_USAGE_TRANSFER_DST_BIT | vkBufferUsageFlags, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &pTknBuffer->vkBuffer, &pTknBuffer->vkDeviceMemory);
        }
    }
    tknWaitForFrame(pGfx);
    if (hostVisible)
    {
        memcpy(pTknBuffer->pMappedData, data, (size_t)size);
        return;
    }
    VkBuffer stagingVkBuffer;
    VkDeviceMemory stagingVkDeviceMemory;
    tknCreateBuffer(pGfx, size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &stagingVkBuffer, &stagingVkDeviceMemory);
    void *pMappedData;
    tknAssertVkResult(vkMapMemory(pGfx->vkDevice, stagingVkDeviceMemory, 0, size, 0, &pMappedData));
    memcpy(pMappedData, data, (size_t)size);
    vkUnmapMemory(pGfx->vkDevice, stagingVkDeviceMemory);
    VkCommandBuffer vkCommandBuffer = tknBeginSingleTimeCommands(pGfx);
    VkBufferCopy vkBufferCopy = {
        .size = size,
    };
    vkCmdCopyBuffer(vkCommandBuffer, stagingVkBuffer, pTknBuffer->vkBuffer, 1, &vkBufferCopy);
    tknEndSingleTimeCommands(pGfx, vkCommandBuffer);
    vkDestroyBuffer(pGfx->vkDevice, stagingVkBuffer, NULL);
    vkFreeMemory(pGfx->vkDevice, stagingVkDeviceMemory, NULL);
}

// No submitted frame may use the buffer any more
void tknDestroyBuffer(TknGfx *pGfx, TknBuffer *pTknBuffer)
{
    vkDestroyBuffer(pGfx->vkDevice, pTknBuffer->vkBuffer, NULL);
    vkFreeMemory(pGfx->vkDevice, pTknBuffer->vkDeviceMemory, NULL);
}

// Called once the submitted frame is done and before the next is recorded: no frame can draw with a retired buffer then
void tknDestroyRetiredBuffers(TknGfx *pGfx)
{
    while (NULL != pGfx->pFirstRetiredBuffer)
    {
        TknRetiredBuffer *pTknRetiredBuffer = pGfx->pFirstRetiredBuffer;
        pGfx->pFirstRetiredBuffer = pTknRetiredBuffer->pNextRetiredBuffer;
        vkDestroyBuffer(pGfx->vkDevice, pTknRetiredBuffer->vkBuffer, NULL);
        vkFreeMemory(pGfx->vkDevice, pTknRetiredBuffer->vkDeviceMemory, NULL);
        tknFree(pTknRetiredBuffer);
    }
}
