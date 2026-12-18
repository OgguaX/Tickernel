#include "tknGfxInternal.h"

// Host-visible and mapped for its whole life: an update is a copy into it. pTknFormat NULL makes one never updated, of size
TknUniformBuffer *tknCreateUniformBuffer(TknGfx *pGfx, TknFormat *pTknFormat, uint32_t size)
{
    TknUniformBuffer *pTknUniformBuffer = tknMalloc(sizeof(TknUniformBuffer));
    pTknUniformBuffer->pTknFormat = pTknFormat;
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

void *tknCreateUniformBufferPtr(void *pTknGfx, void *pFormat)
{
    TknFormat *pTknFormat = (TknFormat *)pFormat;
    // The size of the WGSL struct, which WGSL rounds up to 16 bytes: tint reads it as whole vec4s (as Dawn)
    TknUniformBuffer *pTknUniformBuffer = tknCreateUniformBuffer((TknGfx *)pTknGfx, pTknFormat, (pTknFormat->stride + 15) & ~15u);
    tknAddToHashSet(&pTknFormat->referencePtrHashSet, pTknUniformBuffer);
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
    tknRemoveFromHashSet(&pTknUniformBuffer->pTknFormat->referencePtrHashSet, pTknUniformBuffer);
    tknDestroyUniformBuffer(pGfx, pTknUniformBuffer);
}

// WebGPU's writeBuffer: the data is seen by the work submitted after this call. A submitted frame may still read the
// buffer, so it is waited for first; while a frame is recorded nothing is in flight and the wait returns at once.
void tknUpdateUniformBufferPtr(void *pTknGfx, void *pUniformBuffer, const double *values)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    TknUniformBuffer *pTknUniformBuffer = (TknUniformBuffer *)pUniformBuffer;
    tknWaitForFrame(pGfx);
    tknPackElements(pTknUniformBuffer->pTknFormat, 1, values, pTknUniformBuffer->pMappedData);
}
