#include "tknGfxInternal.h"

// Host-visible and mapped for its whole life: an update is a copy into it
void *tknCreateUniformBufferPtr(void *pTknGfx, uint32_t size)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    // As Dawn: tint reads a uniform struct as whole vec4s, so the buffer is rounded up to 16 bytes and a buffer the size
    // of the WGSL struct holds all that is read
    size = (size + 15) & ~15u;
    TknUniformBuffer *pTknUniformBuffer = tknMalloc(sizeof(TknUniformBuffer));
    pTknUniformBuffer->size = size;
    pTknUniformBuffer->bindGroupPtrHashSet = tknCreateHashSet();
    VkBufferCreateInfo vkBufferCreateInfo = {
        .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .size = size,
        .usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
    };
    tknAssertVkResult(vkCreateBuffer(pGfx->vkDevice, &vkBufferCreateInfo, NULL, &pTknUniformBuffer->vkBuffer));
    VkMemoryRequirements memoryRequirements;
    vkGetBufferMemoryRequirements(pGfx->vkDevice, pTknUniformBuffer->vkBuffer, &memoryRequirements);
    VkMemoryAllocateInfo vkMemoryAllocateInfo = {
        .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize = memoryRequirements.size,
        .memoryTypeIndex = tknGetMemoryTypeIndex(pGfx, memoryRequirements.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT),
    };
    tknAssertVkResult(vkAllocateMemory(pGfx->vkDevice, &vkMemoryAllocateInfo, NULL, &pTknUniformBuffer->vkDeviceMemory));
    tknAssertVkResult(vkBindBufferMemory(pGfx->vkDevice, pTknUniformBuffer->vkBuffer, pTknUniformBuffer->vkDeviceMemory, 0));
    tknAssertVkResult(vkMapMemory(pGfx->vkDevice, pTknUniformBuffer->vkDeviceMemory, 0, size, 0, &pTknUniformBuffer->pMappedData));
    // WebGPU buffers start zeroed
    memset(pTknUniformBuffer->pMappedData, 0, size);
    return pTknUniformBuffer;
}

void tknDestroyUniformBuffer(TknGfx *pGfx, TknUniformBuffer *pTknUniformBuffer)
{
    tknDestroyHashSet(pTknUniformBuffer->bindGroupPtrHashSet);
    vkDestroyBuffer(pGfx->vkDevice, pTknUniformBuffer->vkBuffer, NULL);
    vkFreeMemory(pGfx->vkDevice, pTknUniformBuffer->vkDeviceMemory, NULL);
    tknFree(pTknUniformBuffer);
}

// The bind groups that read it read the empty uniform buffer from then on
void tknDestroyUniformBufferPtr(void *pTknGfx, void *pUniformBuffer)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    TknUniformBuffer *pTknUniformBuffer = (TknUniformBuffer *)pUniformBuffer;
    tknWaitForFrame(pGfx);
    tknUnbindResource(pGfx, &pTknUniformBuffer->bindGroupPtrHashSet, pTknUniformBuffer, pGfx->pEmptyUniformBuffer);
    tknDestroyUniformBuffer(pGfx, pTknUniformBuffer);
}

// WebGPU's writeBuffer: the data is seen by the work submitted after this call. A submitted frame may still read the
// buffer, so it is waited for first; while a frame is recorded nothing is in flight and the wait returns at once.
void tknUpdateUniformBufferPtr(void *pTknGfx, void *pUniformBuffer, const void *data, uint32_t size)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    TknUniformBuffer *pTknUniformBuffer = (TknUniformBuffer *)pUniformBuffer;
    tknAssert(size <= pTknUniformBuffer->size, "Uniform buffer update of %u bytes into %u bytes", size, pTknUniformBuffer->size);
    tknWaitForFrame(pGfx);
    memcpy(pTknUniformBuffer->pMappedData, data, size);
}
