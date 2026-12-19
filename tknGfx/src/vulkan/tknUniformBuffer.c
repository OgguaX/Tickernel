#include "tknGfxInternal.h"

// Host-visible and mapped for its whole life: an update is a copy into it. pTknFormat NULL makes one never updated, of size
TknUniformBuffer *tknCreateUniformBuffer(TknGfx *pGfx, TknFormat *pTknFormat, uint32_t size)
{
    TknUniformBuffer *pTknUniformBuffer = tknMalloc(sizeof(TknUniformBuffer));
    pTknUniformBuffer->pTknFormat = pTknFormat;
    pTknUniformBuffer->size = size;
    pTknUniformBuffer->bindGroupPtrHashSet = tknCreateHashSet();
    tknCreateBuffer(pGfx, size, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &pTknUniformBuffer->vkBuffer, &pTknUniformBuffer->vkDeviceMemory);
    tknAssertVkResult(vkMapMemory(pGfx->vkDevice, pTknUniformBuffer->vkDeviceMemory, 0, size, 0, &pTknUniformBuffer->pMappedData));
    // WebGPU buffers start zeroed
    memset(pTknUniformBuffer->pMappedData, 0, size);
    return pTknUniformBuffer;
}

void *tknCreateUniformBufferPtr(void *pTknGfx, void *pFormat)
{
    TknFormat *pTknFormat = (TknFormat *)pFormat;
    // The size of the WGSL struct, which WGSL rounds up to 16 bytes: tint reads it as whole vec4s (as Dawn)
    return tknCreateUniformBuffer((TknGfx *)pTknGfx, pTknFormat, (pTknFormat->stride + 15) & ~15u);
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
void tknUpdateUniformBufferPtr(void *pTknGfx, void *pUniformBuffer, const double *values)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    TknUniformBuffer *pTknUniformBuffer = (TknUniformBuffer *)pUniformBuffer;
    tknWaitForFrame(pGfx);
    tknPackElements(pTknUniformBuffer->pTknFormat, 1, values, pTknUniformBuffer->pMappedData);
}
