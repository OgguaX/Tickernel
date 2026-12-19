#include <stdarg.h>
#include "tknCore.h"

void tknAssert(bool condition, const char *format, ...)
{
    if (!condition)
    {
        va_list args;
        va_start(args, format);
        fprintf(stderr, "tknGfx: ");
        vfprintf(stderr, format, args);
        fprintf(stderr, "\n");
        va_end(args);
        abort();
    }
}

void *tknMalloc(size_t size)
{
    return malloc(size);
}

void *tknCalloc(size_t count, size_t size)
{
    return calloc(count, size);
}

void tknFree(void *pointer)
{
    free(pointer);
}

TknDynamicArray tknCreateDynamicArray(size_t dataSize, uint32_t maxCount)
{
    TknDynamicArray tknDynamicArray = {
        .maxCount = maxCount,
        .count = 0,
        .dataSize = dataSize,
        .array = tknMalloc(dataSize * maxCount),
    };
    return tknDynamicArray;
}

void tknDestroyDynamicArray(TknDynamicArray tknDynamicArray)
{
    tknFree(tknDynamicArray.array);
}

void tknAddToDynamicArray(TknDynamicArray *pTknDynamicArray, void *pData)
{
    if (pTknDynamicArray->count >= pTknDynamicArray->maxCount)
    {
        pTknDynamicArray->maxCount *= 2;
        void *newArray = tknMalloc(pTknDynamicArray->dataSize * pTknDynamicArray->maxCount);
        memcpy(newArray, pTknDynamicArray->array, pTknDynamicArray->dataSize * pTknDynamicArray->count);
        tknFree(pTknDynamicArray->array);
        pTknDynamicArray->array = newArray;
    }
    memcpy((char *)pTknDynamicArray->array + pTknDynamicArray->count * pTknDynamicArray->dataSize, pData, pTknDynamicArray->dataSize);
    pTknDynamicArray->count++;
}

void *tknGetFromDynamicArray(TknDynamicArray *pTknDynamicArray, uint32_t index)
{
    tknAssert(index < pTknDynamicArray->count, "Index %u is out of bounds for count %u", index, pTknDynamicArray->count);
    return (char *)pTknDynamicArray->array + index * pTknDynamicArray->dataSize;
}

void tknClearDynamicArray(TknDynamicArray *pTknDynamicArray)
{
    pTknDynamicArray->count = 0;
}
