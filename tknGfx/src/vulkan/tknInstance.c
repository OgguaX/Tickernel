#include "tknGfxInternal.h"

void *tknCreateInstancePtr(void *pTknGfx, void *pInstanceFormat, uint32_t instanceCount, const double *instances)
{
    TknInstance *pTknInstance = tknCalloc(1, sizeof(TknInstance));
    pTknInstance->pTknFormat = (TknFormat *)pInstanceFormat;
    tknAddToHashSet(&pTknInstance->pTknFormat->referencePtrHashSet, pTknInstance);
    tknUpdateInstancePtr(pTknGfx, pTknInstance, instanceCount, 0, instanceCount, instances);
    return pTknInstance;
}

void tknDestroyInstancePtr(void *pTknGfx, void *pInstance)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    TknInstance *pTknInstance = (TknInstance *)pInstance;
    tknWaitForFrame(pGfx);
    tknRemoveFromHashSet(&pTknInstance->pTknFormat->referencePtrHashSet, pTknInstance);
    tknDestroyBuffer(pGfx, &pTknInstance->buffer);
    tknFree(pTknInstance);
}

// As writeBuffer at the offset of firstInstance (tknWriteBuffer), packed straight into the mapped buffer. A buffer that
// grows keeps the instances written before: the old one is still mapped (tknGrowBuffer).
void tknUpdateInstancePtr(void *pTknGfx, void *pInstance, uint32_t instanceCount, uint32_t firstInstance, uint32_t writeCount, const double *instances)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    TknInstance *pTknInstance = (TknInstance *)pInstance;
    tknAssert(firstInstance + writeCount <= instanceCount, "Instances %u to %u written past the instance count %u", firstInstance, firstInstance + writeCount, instanceCount);
    uint32_t stride = pTknInstance->pTknFormat->stride;
    if ((VkDeviceSize)stride * instanceCount > pTknInstance->buffer.capacity)
    {
        void *pOldMappedData = pTknInstance->buffer.pMappedData;
        tknGrowBuffer(pGfx, &pTknInstance->buffer, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, true, (VkDeviceSize)stride * instanceCount);
        if (0 != pTknInstance->instanceCount)
        {
            memcpy(pTknInstance->buffer.pMappedData, pOldMappedData, (size_t)stride * pTknInstance->instanceCount);
        }
    }
    tknWaitForFrame(pGfx);
    tknPackElements(pTknInstance->pTknFormat, writeCount, instances, (uint8_t *)pTknInstance->buffer.pMappedData + (size_t)stride * firstInstance);
    pTknInstance->instanceCount = instanceCount;
}
