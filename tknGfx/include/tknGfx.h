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

// Whether the GPU samples textures of the format: the compressed ones are WebGPU's optional features, BC7 those of
// desktop GPUs (texture-compression-bc), ASTC those of mobile ones (texture-compression-astc); Apple's have both
bool tknIsTextureFormatSupported(void *pTknGfx, uint32_t textureFormat);
// A texture of width x height texels, sampled as an attachment is but of its own size, zeroed until written. The texels
// of a compressed format come in blocks of 4 x 4, so width and height are multiples of 4.
void *tknCreateTexturePtr(void *pTknGfx, uint32_t textureFormat, uint32_t width, uint32_t height);
void tknDestroyTexturePtr(void *pTknGfx, void *pTexture);
// WebGPU's writeTexture: the size bytes of data are the texels of the width x height rectangle at x, y, row by row; of a
// compressed format, the rectangle is of whole blocks and data its blocks, row by row
void tknUpdateTexturePtr(void *pTknGfx, void *pTexture, uint32_t x, uint32_t y, uint32_t width, uint32_t height, const void *data, uint32_t size);

// Fonts (FreeType, in C on every platform): a font's glyphs come from the first of its font files that has them, rendered
// into its texture, an R8 atlas of atlasLength x atlasLength, as they are first loaded. A library destroys its fonts.
void *tknCreateFontLibraryPtr(void);
void tknDestroyFontLibraryPtr(void *pFontLibrary, void *pTknGfx);
// NULL if a font file cannot be read. boldStrengths, NULL for none, are in 26.6 pixels, one per font file. The ascender
// and descender, in pixels, are those of all the font files.
void *tknCreateFontPtr(void *pFontLibrary, void *pTknGfx, uint32_t fontPathCount, const char *const *fontPaths, uint32_t fontSize, uint32_t atlasLength, const int32_t *boldStrengths, void **ppTexture, int32_t *pMaxAscender, int32_t *pMinDescender);
void tknDestroyFontPtr(void *pFontLibrary, void *pFont, void *pTknGfx);
// The glyph of unicode, in pixels: its texels at x, y in the atlas and its metrics. *pHasLoaded false means it is new in
// the atlas, to be flushed. False if no font renders it or the atlas is full.
bool tknLoadCharPtr(void *pFont, uint32_t unicode, bool *pHasLoaded, uint32_t *pX, uint32_t *pY, uint32_t *pWidth, uint32_t *pHeight, int32_t *pBearingX, int32_t *pBearingY, uint32_t *pAdvance);
// Uploads the glyphs loaded since the last flush
void tknFlushFontPtr(void *pFont, void *pTknGfx);

// magFilter and minFilter are TKN_FILTER_*, addressModeU and addressModeV TKN_ADDRESS_MODE_*; textures have no mipmaps
void *tknCreateSamplerPtr(void *pTknGfx, uint32_t magFilter, uint32_t minFilter, uint32_t addressModeU, uint32_t addressModeV);
void tknDestroySamplerPtr(void *pTknGfx, void *pSampler);

// A format, as Tickernel main's: the layout of an element of a buffer, fieldCount fields one after another without
// padding, field i being counts[i] values of types[i] (TKN_TYPE_*). The format decides the layout and the shader declares
// it: the fields are ordered to start each at its WGSL alignment, as a vec3f followed by an f32. A format outlives the
// buffers made with it.
// The buffers take their elements as values: those of each element field by field, as doubles, which hold every f32,
// i32 and u32 exactly.
void *tknCreateFormatPtr(void *pTknGfx, uint32_t fieldCount, const uint32_t *types, const uint32_t *counts);
void tknDestroyFormatPtr(void *pTknGfx, void *pFormat);

// One element of pFormat; WGSL rounds a struct's size up to 16 bytes, so does the buffer
void *tknCreateUniformBufferPtr(void *pTknGfx, void *pFormat);
void tknDestroyUniformBufferPtr(void *pTknGfx, void *pUniformBuffer);
void tknUpdateUniformBufferPtr(void *pTknGfx, void *pUniformBuffer, const double *values);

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

// vertexCount vertices of pVertexFormat; the indices are written in indexFormat
void *tknCreateMeshPtr(void *pTknGfx, void *pVertexFormat, uint32_t vertexCount, const double *vertices, uint32_t indexFormat, uint32_t indexCount, const uint32_t *indices);
void tknDestroyMeshPtr(void *pTknGfx, void *pMesh);
void tknUpdateMeshPtr(void *pTknGfx, void *pMesh, uint32_t vertexCount, const double *vertices, uint32_t indexCount, const uint32_t *indices);

void *tknCreateInstancePtr(void *pTknGfx, void *pInstanceFormat, uint32_t instanceCount, const double *instances);
void tknDestroyInstancePtr(void *pTknGfx, void *pInstance);
// Draws instanceCount instances from then on, and writes writeCount of them from firstInstance, as writeBuffer at an
// offset; the others keep what was written to them before, and those never written are undefined
void tknUpdateInstancePtr(void *pTknGfx, void *pInstance, uint32_t instanceCount, uint32_t firstInstance, uint32_t writeCount, const double *instances);

// The fields of pVertexFormat, read per vertex from the mesh, then those of pInstanceFormat, read per instance, are the
// inputs at @location 0, 1, ...; a field of count values of a type is read as the vertex format of count of them. A NULL
// format has no fields. Every @location input of the vertex entry point must be one of them.
// Target formats are taken from the attachments. Color attachment i blends if blendEnableds[i], as WebGPU's GPUBlendState
// blends[6 * i] to blends[6 * i + 5]: the color's operation (TKN_BLEND_OPERATION_*), source and destination factors
// (TKN_BLEND_FACTOR_*), then the alpha's. pDepthStencilAttachment NULL disables depth and stencil testing; the depth
// parameters are ignored without a depth format, the stencil ones without a stencil format. The stencil test compares the
// reference (tknSetStencilReferencePtr) to the stored value with stencilCompareFunction, a fragment that passes it (and
// the depth test) applies stencilPassOperation (TKN_STENCIL_OPERATION_*) to it, as WebGPU's front and back faces alike.
void *tknCreatePipelinePtr(void *pTknGfx, void *pShader, const char *vertexEntryPoint, const char *fragmentEntryPoint, void *pVertexFormat, void *pInstanceFormat, uint32_t bindGroupLayoutCount, void *const *bindGroupLayoutPtrs, uint32_t colorAttachmentCount, void *const *colorAttachmentPtrs, const bool *blendEnableds, const uint32_t *blends, uint32_t cullMode, void *pDepthStencilAttachment, bool depthWriteEnabled, uint32_t depthCompareFunction, uint32_t stencilCompareFunction, uint32_t stencilPassOperation);
void tknDestroyPipelinePtr(void *pTknGfx, void *pPipeline);

// Color attachment i is described by element i of every array; clearColors holds r, g, b, a per attachment.
// pDepthStencilAttachment NULL means no depth-stencil attachment; the depth parameters are ignored without a depth format,
// the stencil ones without a stencil format. The stencil reference starts at 0, as WebGPU's.
void tknBeginRenderPassPtr(void *pTknGfx, uint32_t colorAttachmentCount, void *const *colorAttachmentPtrs, const uint32_t *colorLoadOps, const uint32_t *colorStoreOps, const float *clearColors, void *pDepthStencilAttachment, uint32_t depthLoadOp, uint32_t depthStoreOp, float depthClearValue, uint32_t stencilLoadOp, uint32_t stencilStoreOp, uint32_t stencilClearValue);
void tknEndRenderPassPtr(void *pTknGfx);
void tknSetPipelinePtr(void *pTknGfx, void *pPipeline);
void tknSetStencilReferencePtr(void *pTknGfx, uint32_t reference);
void tknSetBindGroupPtr(void *pTknGfx, uint32_t groupIndex, void *pBindGroup);
// Draws without a vertex buffer, for a vertex entry point with no inputs
void tknDrawPtr(void *pTknGfx, uint32_t vertexCount, uint32_t instanceCount);
// pInstance NULL draws one instance of a pipeline with no per-instance inputs
void tknDrawMeshPtr(void *pTknGfx, void *pMesh, void *pInstance);
