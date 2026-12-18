#include "tknGfxInternal.h"

void *tknCreateInstancePtr(void *pTknGfx, void *pInstanceFormat, uint32_t instanceCount, const double *instances)
{
    TknInstance *pTknInstance = tknCalloc(1, sizeof(TknInstance));
    pTknInstance->pTknFormat = (TknFormat *)pInstanceFormat;
    tknUpdateInstancePtr(pTknGfx, pTknInstance, instanceCount, instances);
    return pTknInstance;
}

void tknDestroyInstancePtr(void *pTknGfx, void *pInstance)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    TknInstance *pTknInstance = (TknInstance *)pInstance;
    tknWaitForFrame(pGfx);
    tknDestroyBuffer(pGfx, &pTknInstance->buffer);
    tknFree(pTknInstance);
}

void tknUpdateInstancePtr(void *pTknGfx, void *pInstance, uint32_t instanceCount, const double *instances)
{
    TknInstance *pTknInstance = (TknInstance *)pInstance;
    void *data = tknPackElements(pTknInstance->pTknFormat, instanceCount, instances);
    tknWriteBuffer((TknGfx *)pTknGfx, &pTknInstance->buffer, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, true, data, (VkDeviceSize)pTknInstance->pTknFormat->stride * instanceCount);
    tknFree(data);
    pTknInstance->instanceCount = instanceCount;
}
