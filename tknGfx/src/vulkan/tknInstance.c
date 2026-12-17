#include "tknGfxInternal.h"

void *tknCreateInstancePtr(void *pTknGfx, const void *instances, uint32_t instancesSize, uint32_t instanceCount)
{
    TknInstance *pTknInstance = tknCalloc(1, sizeof(TknInstance));
    tknUpdateInstancePtr(pTknGfx, pTknInstance, instances, instancesSize, instanceCount);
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

void tknUpdateInstancePtr(void *pTknGfx, void *pInstance, const void *instances, uint32_t instancesSize, uint32_t instanceCount)
{
    TknInstance *pTknInstance = (TknInstance *)pInstance;
    tknWriteBuffer((TknGfx *)pTknGfx, &pTknInstance->buffer, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, true, instances, instancesSize);
    pTknInstance->instanceCount = instanceCount;
}
