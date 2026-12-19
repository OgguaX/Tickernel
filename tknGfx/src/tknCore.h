#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tknGfx.h"

// The C every platform of tknGfx compiles (src/*.c): what Tickernel main's tknCore is, and the fonts (tknFont.c)

void tknAssert(bool condition, const char *format, ...);
// Every allocation goes through these, so a custom allocator can replace them in one place
void *tknMalloc(size_t size);
void *tknCalloc(size_t count, size_t size);
void tknFree(void *pointer);

typedef struct TknListNode
{
    void *pointer;
    struct TknListNode *pNextNode;
} TknListNode;

// A set of pointers
typedef struct TknHashSet
{
    uint32_t capacity; // A power of two
    uint32_t count;
    TknListNode **nodePtrs;
} TknHashSet;

TknHashSet tknCreateHashSet(void);
void tknDestroyHashSet(TknHashSet tknHashSet);
void tknAddToHashSet(TknHashSet *pTknHashSet, void *pointer);
void tknRemoveFromHashSet(TknHashSet *pTknHashSet, void *pointer);

// Tickernel main's: count elements of dataSize bytes, in an array that doubles when full
typedef struct TknDynamicArray
{
    uint32_t maxCount;
    uint32_t count;
    size_t dataSize;
    void *array;
} TknDynamicArray;

TknDynamicArray tknCreateDynamicArray(size_t dataSize, uint32_t maxCount);
void tknDestroyDynamicArray(TknDynamicArray tknDynamicArray);
void tknAddToDynamicArray(TknDynamicArray *pTknDynamicArray, void *pData);
void *tknGetFromDynamicArray(TknDynamicArray *pTknDynamicArray, uint32_t index);
void tknClearDynamicArray(TknDynamicArray *pTknDynamicArray);
