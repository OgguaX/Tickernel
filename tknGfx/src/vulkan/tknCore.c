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

// Pointers are aligned: their low bits carry no information
static uint32_t tknGetHashSetIndex(uint32_t capacity, void *pointer)
{
    return (uint32_t)((uintptr_t)pointer >> 4) & (capacity - 1);
}

TknHashSet tknCreateHashSet(void)
{
    TknHashSet tknHashSet = {
        .capacity = 4,
        .count = 0,
        .nodePtrs = tknCalloc(4, sizeof(TknListNode *)),
    };
    return tknHashSet;
}

void tknDestroyHashSet(TknHashSet tknHashSet)
{
    for (uint32_t nodeIndex = 0; nodeIndex < tknHashSet.capacity; nodeIndex++)
    {
        TknListNode *pNode = tknHashSet.nodePtrs[nodeIndex];
        while (NULL != pNode)
        {
            TknListNode *pNextNode = pNode->pNextNode;
            tknFree(pNode);
            pNode = pNextNode;
        }
    }
    tknFree(tknHashSet.nodePtrs);
}

void tknAddToHashSet(TknHashSet *pTknHashSet, void *pointer)
{
    for (TknListNode *pNode = pTknHashSet->nodePtrs[tknGetHashSetIndex(pTknHashSet->capacity, pointer)]; NULL != pNode; pNode = pNode->pNextNode)
    {
        if (pointer == pNode->pointer)
        {
            return;
        }
    }
    if (pTknHashSet->count >= pTknHashSet->capacity * 3 / 4)
    {
        uint32_t newCapacity = pTknHashSet->capacity * 2;
        TknListNode **newNodePtrs = tknCalloc(newCapacity, sizeof(TknListNode *));
        for (uint32_t nodeIndex = 0; nodeIndex < pTknHashSet->capacity; nodeIndex++)
        {
            TknListNode *pNode = pTknHashSet->nodePtrs[nodeIndex];
            while (NULL != pNode)
            {
                TknListNode *pNextNode = pNode->pNextNode;
                uint32_t newIndex = tknGetHashSetIndex(newCapacity, pNode->pointer);
                pNode->pNextNode = newNodePtrs[newIndex];
                newNodePtrs[newIndex] = pNode;
                pNode = pNextNode;
            }
        }
        tknFree(pTknHashSet->nodePtrs);
        pTknHashSet->nodePtrs = newNodePtrs;
        pTknHashSet->capacity = newCapacity;
    }
    uint32_t index = tknGetHashSetIndex(pTknHashSet->capacity, pointer);
    TknListNode *pNewNode = tknMalloc(sizeof(TknListNode));
    pNewNode->pointer = pointer;
    pNewNode->pNextNode = pTknHashSet->nodePtrs[index];
    pTknHashSet->nodePtrs[index] = pNewNode;
    pTknHashSet->count++;
}

void tknRemoveFromHashSet(TknHashSet *pTknHashSet, void *pointer)
{
    TknListNode **ppNode = &pTknHashSet->nodePtrs[tknGetHashSetIndex(pTknHashSet->capacity, pointer)];
    while (NULL != *ppNode)
    {
        if (pointer == (*ppNode)->pointer)
        {
            TknListNode *pNode = *ppNode;
            *ppNode = pNode->pNextNode;
            tknFree(pNode);
            pTknHashSet->count--;
            return;
        }
        ppNode = &(*ppNode)->pNextNode;
    }
}
