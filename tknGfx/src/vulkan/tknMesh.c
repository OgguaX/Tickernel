#include "tknGfxInternal.h"

// indexFormat is a VkIndexType
void *tknCreateMeshPtr(void *pTknGfx, void *pVertexFormat, uint32_t vertexCount, const double *vertices, uint32_t indexFormat, uint32_t indexCount, const uint32_t *indices)
{
    TknMesh *pTknMesh = tknCalloc(1, sizeof(TknMesh));
    pTknMesh->pTknFormat = (TknFormat *)pVertexFormat;
    tknAddToHashSet(&pTknMesh->pTknFormat->referencePtrHashSet, pTknMesh);
    pTknMesh->vkIndexType = (VkIndexType)indexFormat;
    tknUpdateMeshPtr(pTknGfx, pTknMesh, vertexCount, vertices, indexCount, indices);
    return pTknMesh;
}

void tknDestroyMeshPtr(void *pTknGfx, void *pMesh)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    TknMesh *pTknMesh = (TknMesh *)pMesh;
    tknWaitForFrame(pGfx);
    tknRemoveFromHashSet(&pTknMesh->pTknFormat->referencePtrHashSet, pTknMesh);
    tknDestroyBuffer(pGfx, &pTknMesh->vertexBuffer);
    tknDestroyBuffer(pGfx, &pTknMesh->indexBuffer);
    tknFree(pTknMesh);
}

void tknUpdateMeshPtr(void *pTknGfx, void *pMesh, uint32_t vertexCount, const double *vertices, uint32_t indexCount, const uint32_t *indices)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    TknMesh *pTknMesh = (TknMesh *)pMesh;
    size_t vertexSize = (size_t)pTknMesh->pTknFormat->stride * vertexCount;
    void *vertexData = tknMalloc(vertexSize);
    tknPackElements(pTknMesh->pTknFormat, vertexCount, vertices, vertexData);
    tknWriteBuffer(pGfx, &pTknMesh->vertexBuffer, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, vertexData, vertexSize);
    tknFree(vertexData);
    if (VK_INDEX_TYPE_UINT16 == pTknMesh->vkIndexType)
    {
        uint16_t *indexData = tknMalloc(sizeof(uint16_t) * indexCount);
        for (uint32_t indexIndex = 0; indexIndex < indexCount; indexIndex++)
        {
            indexData[indexIndex] = (uint16_t)indices[indexIndex];
        }
        tknWriteBuffer(pGfx, &pTknMesh->indexBuffer, VK_BUFFER_USAGE_INDEX_BUFFER_BIT, indexData, sizeof(uint16_t) * indexCount);
        tknFree(indexData);
    }
    else
    {
        tknWriteBuffer(pGfx, &pTknMesh->indexBuffer, VK_BUFFER_USAGE_INDEX_BUFFER_BIT, indices, sizeof(uint32_t) * indexCount);
    }
    pTknMesh->indexCount = indexCount;
}
