#include "tknGfxInternal.h"

void *tknCreateUniformBufferPtr(void *pTknGfx, void *pFormat)
{
    TknUniformBuffer *pTknUniformBuffer = tknCalloc(1, sizeof(TknUniformBuffer));
    pTknUniformBuffer->pTknFormat = (TknFormat *)pFormat;
    // The size of the WGSL struct, which WGSL rounds up to 16 bytes: tint reads it as whole vec4s (as Dawn)
    VkDeviceSize size = (pTknUniformBuffer->pTknFormat->stride + 15) & ~15u;
    tknCreateBuffer((TknGfx *)pTknGfx, &pTknUniformBuffer->buffer, size, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
    // WebGPU buffers start zeroed
    memset(pTknUniformBuffer->buffer.pMappedData, 0, (size_t)size);
    return pTknUniformBuffer;
}

void tknDestroyUniformBufferPtr(void *pTknGfx, void *pUniformBuffer)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    TknUniformBuffer *pTknUniformBuffer = (TknUniformBuffer *)pUniformBuffer;
    tknWaitForFrame(pGfx);
    tknDestroyBuffer(pGfx, &pTknUniformBuffer->buffer);
    tknFree(pTknUniformBuffer);
}

// WebGPU's writeBuffer: the data is seen by the work submitted after this call
void tknUpdateUniformBufferPtr(void *pTknGfx, void *pUniformBuffer, const double *values)
{
    TknUniformBuffer *pTknUniformBuffer = (TknUniformBuffer *)pUniformBuffer;
    tknPackElements(pTknUniformBuffer->pTknFormat, 1, values, pTknUniformBuffer->buffer.pMappedData);
}
