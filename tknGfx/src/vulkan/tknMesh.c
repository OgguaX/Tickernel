#include "tknGfxInternal.h"

// indexFormat is a VkIndexType
void *tknCreateMeshPtr(void *pTknGfx, const void *vertices, uint32_t verticesSize, uint32_t indexFormat, const void *indices, uint32_t indexCount)
{
    TknMesh *pTknMesh = tknCalloc(1, sizeof(TknMesh));
    pTknMesh->vkIndexType = (VkIndexType)indexFormat;
    tknUpdateMeshPtr(pTknGfx, pTknMesh, vertices, verticesSize, indices, indexCount);
    return pTknMesh;
}

void tknDestroyMeshPtr(void *pTknGfx, void *pMesh)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    TknMesh *pTknMesh = (TknMesh *)pMesh;
    tknWaitForFrame(pGfx);
    tknDestroyBuffer(pGfx, &pTknMesh->vertexBuffer);
    tknDestroyBuffer(pGfx, &pTknMesh->indexBuffer);
    tknFree(pTknMesh);
}

void tknUpdateMeshPtr(void *pTknGfx, void *pMesh, const void *vertices, uint32_t verticesSize, const void *indices, uint32_t indexCount)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    TknMesh *pTknMesh = (TknMesh *)pMesh;
    VkDeviceSize indexSize = VK_INDEX_TYPE_UINT16 == pTknMesh->vkIndexType ? sizeof(uint16_t) : sizeof(uint32_t);
    tknWriteBuffer(pGfx, &pTknMesh->vertexBuffer, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, false, vertices, verticesSize);
    tknWriteBuffer(pGfx, &pTknMesh->indexBuffer, VK_BUFFER_USAGE_INDEX_BUFFER_BIT, false, indices, indexSize * indexCount);
    pTknMesh->indexCount = indexCount;
}
