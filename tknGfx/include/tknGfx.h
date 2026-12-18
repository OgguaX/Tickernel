#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

void *tknCreateGfxPtr(void *pPlatformContext);
void tknDestroyGfxPtr(void *pTknGfx);

void tknBeginFramePtr(void *pTknGfx, uint32_t width, uint32_t height);
void tknEndFramePtr(void *pTknGfx);

void *tknGetSwapchainAttachmentPtr(void *pTknGfx);
void *tknCreateAttachmentPtr(void *pTknGfx, uint32_t textureFormat);
void tknDestroyAttachmentPtr(void *pTknGfx, void *pAttachment);

void *tknCreateUniformBufferPtr(void *pTknGfx, uint32_t size);
void tknDestroyUniformBufferPtr(void *pTknGfx, void *pUniformBuffer);
void tknUpdateUniformBufferPtr(void *pTknGfx, void *pUniformBuffer, const void *data, uint32_t size);

// "wgsl" on the Web, "spv" on Vulkan: the code tknCreateShaderPtr takes is that of <format>Shaders/<name>.<format>
const char *tknGetShaderFormat(void);
void *tknCreateShaderPtr(void *pTknGfx, const void *code, uint32_t codeSize);
void tknDestroyShaderPtr(void *pTknGfx, void *pShader);

// The layout of the bindings of group that the shaders use, visible to the stages that use each. A layout shared by
// several pipelines is made from all their shaders; one no shader uses is empty, for a group a pipeline leaves unused.
void *tknCreateBindGroupLayoutPtr(void *pTknGfx, uint32_t shaderCount, void *const *shaderPtrs, uint32_t group);
void tknDestroyBindGroupLayoutPtr(void *pTknGfx, void *pBindGroupLayout);

void *tknCreateBindGroupPtr(void *pTknGfx, void *pBindGroupLayout, uint32_t entryCount, const uint32_t *bindings, void *const *resourcePtrs);
void tknDestroyBindGroupPtr(void *pTknGfx, void *pBindGroup);

void *tknCreateMeshPtr(void *pTknGfx, const void *vertices, uint32_t verticesSize, uint32_t indexFormat, const void *indices, uint32_t indexCount);
void tknDestroyMeshPtr(void *pTknGfx, void *pMesh);
void tknUpdateMeshPtr(void *pTknGfx, void *pMesh, const void *vertices, uint32_t verticesSize, const void *indices, uint32_t indexCount);

void *tknCreateInstancePtr(void *pTknGfx, const void *instances, uint32_t instancesSize, uint32_t instanceCount);
void tknDestroyInstancePtr(void *pTknGfx, void *pInstance);
void tknUpdateInstancePtr(void *pTknGfx, void *pInstance, const void *instances, uint32_t instancesSize, uint32_t instanceCount);

// The buffer layouts, as WebGPU's GPUVertexBufferLayout: the mesh's vertex buffer, read per vertex, and the instance buffer,
// read per instance. Attributes 0 to vertexAttributeCount - 1 are the vertex buffer's, the next instanceAttributeCount the
// instance buffer's: attribute i is read at attributeOffsets[i] of its vertex or instance as attributeFormats[i]
// (TKN_VERTEX_FORMAT_*) into @location(attributeLocations[i]). A buffer with no attributes is not used.
// Every @location input of the vertex entry point must be one of the attributes. Target formats are taken from the attachments.
// pDepthAttachment NULL disables depth testing; the depth parameters are then ignored.
void *tknCreatePipelinePtr(void *pTknGfx, void *pShader, const char *vertexEntryPoint, const char *fragmentEntryPoint, uint32_t vertexAttributeCount, uint32_t instanceAttributeCount, const uint32_t *attributeLocations, const uint32_t *attributeFormats, const uint32_t *attributeOffsets, uint32_t vertexStride, uint32_t instanceStride, uint32_t bindGroupLayoutCount, void *const *bindGroupLayoutPtrs, uint32_t colorAttachmentCount, void *const *colorAttachmentPtrs, uint32_t cullMode, void *pDepthAttachment, bool depthWriteEnabled, uint32_t depthCompareFunction);
void tknDestroyPipelinePtr(void *pTknGfx, void *pPipeline);

// Color attachment i is described by element i of every array; clearColors holds r, g, b, a per attachment.
// pDepthAttachment NULL means no depth attachment; the depth parameters are then ignored.
void tknBeginRenderPassPtr(void *pTknGfx, uint32_t colorAttachmentCount, void *const *colorAttachmentPtrs, const uint32_t *colorLoadOps, const uint32_t *colorStoreOps, const float *clearColors, void *pDepthAttachment, uint32_t depthLoadOp, uint32_t depthStoreOp, float depthClearValue);
void tknEndRenderPassPtr(void *pTknGfx);
void tknSetPipelinePtr(void *pTknGfx, void *pPipeline);
void tknSetBindGroupPtr(void *pTknGfx, uint32_t groupIndex, void *pBindGroup);
// Draws without a vertex buffer, for a vertex entry point with no inputs
void tknDrawPtr(void *pTknGfx, uint32_t vertexCount, uint32_t instanceCount);
// pInstance NULL draws one instance of a pipeline with no per-instance inputs
void tknDrawMeshPtr(void *pTknGfx, void *pMesh, void *pInstance);
