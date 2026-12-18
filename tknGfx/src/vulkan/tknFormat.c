#include "tknGfxInternal.h"

// types are VkFormats of one 32-bit value
void *tknCreateFormatPtr(void *pTknGfx, uint32_t fieldCount, const uint32_t *types, const uint32_t *counts)
{
    TknFormat *pTknFormat = tknMalloc(sizeof(TknFormat));
    pTknFormat->fieldCount = fieldCount;
    pTknFormat->types = tknMalloc(sizeof(VkFormat) * fieldCount);
    pTknFormat->counts = tknMalloc(sizeof(uint32_t) * fieldCount);
    pTknFormat->valueCount = 0;
    for (uint32_t fieldIndex = 0; fieldIndex < fieldCount; fieldIndex++)
    {
        VkFormat type = (VkFormat)types[fieldIndex];
        tknAssert(VK_FORMAT_R32_UINT == type || VK_FORMAT_R32_SINT == type || VK_FORMAT_R32_SFLOAT == type, "Field %u has no type %u", fieldIndex, types[fieldIndex]);
        pTknFormat->types[fieldIndex] = type;
        pTknFormat->counts[fieldIndex] = counts[fieldIndex];
        pTknFormat->valueCount += counts[fieldIndex];
    }
    pTknFormat->stride = (uint32_t)sizeof(uint32_t) * pTknFormat->valueCount;
    pTknFormat->referencePtrHashSet = tknCreateHashSet();
    return pTknFormat;
}

void tknDestroyFormatPtr(void *pTknGfx, void *pFormat)
{
    TknFormat *pTknFormat = (TknFormat *)pFormat;
    tknAssert(0 == pTknFormat->referencePtrHashSet.count, "Format destroyed with %u meshes, instances or uniform buffers made with it", pTknFormat->referencePtrHashSet.count);
    tknDestroyHashSet(pTknFormat->referencePtrHashSet);
    tknFree(pTknFormat->types);
    tknFree(pTknFormat->counts);
    tknFree(pTknFormat);
}

// The bytes of elementCount elements of the format, from their values; freed with tknFree
void tknPackElements(TknFormat *pTknFormat, uint32_t elementCount, const double *values, void *pData)
{
    uint32_t *data = pData;
    uint32_t valueIndex = 0;
    for (uint32_t elementIndex = 0; elementIndex < elementCount; elementIndex++)
    {
        for (uint32_t fieldIndex = 0; fieldIndex < pTknFormat->fieldCount; fieldIndex++)
        {
            for (uint32_t componentIndex = 0; componentIndex < pTknFormat->counts[fieldIndex]; componentIndex++, valueIndex++)
            {
                double value = values[valueIndex];
                if (VK_FORMAT_R32_SFLOAT == pTknFormat->types[fieldIndex])
                {
                    float floatValue = (float)value;
                    memcpy(&data[valueIndex], &floatValue, sizeof(float));
                }
                else
                {
                    // An integer field keeps the low 32 bits of the value, as string.pack: the same bits for i32 and u32
                    data[valueIndex] = (uint32_t)(int64_t)value;
                }
            }
        }
    }
}
