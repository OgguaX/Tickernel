#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vulkan/vulkan.h>
#include <spirv_reflect.h>
#include "tknGfx.h"

// pPlatformContext of tknCreateGfxPtr, only read during that call. The host declares it alike: tknGfx.h declares no
// platform's types. The host creates the instance (Vulkan 1.2 or later) and the surface, and destroys them after
// tknDestroyGfxPtr; width and height are the drawable size until the first tknBeginFramePtr.
typedef struct TknVulkanPlatformContext
{
    VkInstance vkInstance;
    VkSurfaceKHR vkSurface;
    uint32_t width;
    uint32_t height;
} TknVulkanPlatformContext;

// WebGPU's maxColorAttachments, maxBindGroups, maxBindingsPerBindGroup (as far as tknGfx goes) and maxVertexAttributes
#define TKN_MAX_COLOR_ATTACHMENT_COUNT 8
#define TKN_MAX_BIND_GROUP_COUNT 4
#define TKN_MAX_BINDING_COUNT 16
#define TKN_MAX_VERTEX_ATTRIBUTE_COUNT 16
// Vulkan's guaranteed maxUniformBufferRange, within WebGPU's maxUniformBufferBindingSize: the size of the empty uniform
// buffer, which must fit every uniform binding
#define TKN_MAX_UNIFORM_BINDING_SIZE 16384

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

// The SPIR-V's module and its reflection, for the bind group layouts and the pipelines made from it
typedef struct TknShader
{
    SpvReflectShaderModule spvReflectShaderModule;
    VkShaderModule vkShaderModule;
} TknShader;

// Also a texture (tknCreateTexturePtr): an image of its own size, which the frame does not resize
typedef struct TknAttachment
{
    VkFormat vkFormat;
    VkImageAspectFlags vkImageAspectFlags;
    VkImage vkImage;
    VkDeviceMemory vkDeviceMemory; // Unused by the swapchain attachment, whose images belong to the swapchain
    VkImageView vkImageView;
    VkImageLayout vkImageLayout;           // Recorded layout, updated by tknTransitionAttachment
    TknHashSet bindGroupPtrHashSet; // The bind groups that sample it: rewritten when it is resized or destroyed
} TknAttachment;

// The types are VkFormats of one 32-bit value: VK_FORMAT_R32_UINT, VK_FORMAT_R32_SINT or VK_FORMAT_R32_SFLOAT
typedef struct TknFormat
{
    uint32_t fieldCount;
    VkFormat *types;
    uint32_t *counts;
    uint32_t stride; // The size of an element: 4 bytes a value
} TknFormat;

typedef struct TknUniformBuffer
{
    TknFormat *pTknFormat;
    VkBuffer vkBuffer;
    VkDeviceMemory vkDeviceMemory;
    void *pMappedData;
    uint32_t size;
    TknHashSet bindGroupPtrHashSet; // The bind groups that read it: rebound to the empty uniform buffer when it is destroyed
} TknUniformBuffer;

// A buffer that grows when written (tknWriteBuffer)
typedef struct TknBuffer
{
    VkBuffer vkBuffer; // VK_NULL_HANDLE until the first write
    VkDeviceMemory vkDeviceMemory;
    VkDeviceSize capacity;
    void *pMappedData; // Host-visible buffers only
} TknBuffer;

// A replaced buffer, destroyed once no submitted frame can draw with it
typedef struct TknRetiredBuffer
{
    VkBuffer vkBuffer;
    VkDeviceMemory vkDeviceMemory;
    struct TknRetiredBuffer *pNextRetiredBuffer;
} TknRetiredBuffer;

// Device-local: written through a staging buffer, as it changes rarely
typedef struct TknMesh
{
    TknFormat *pTknFormat;
    TknBuffer vertexBuffer;
    TknBuffer indexBuffer;
    VkIndexType vkIndexType;
    uint32_t indexCount;
} TknMesh;

// Host-visible: packed into straight, as it may change every frame
typedef struct TknInstance
{
    TknFormat *pTknFormat;
    TknBuffer buffer;
    uint32_t instanceCount;
} TknInstance;

typedef struct TknSampler
{
    VkSampler vkSampler;
    TknHashSet bindGroupPtrHashSet; // The bind groups that use it: rebound to the empty sampler when it is destroyed
} TknSampler;

typedef struct TknBindGroupLayout
{
    VkDescriptorSetLayout vkDescriptorSetLayout;
    uint32_t entryCount;
    uint32_t *bindings;
    VkDescriptorType *vkDescriptorTypes;
    uint32_t *minBindingSizes; // Checked as WebGPU does when a bind group is created: Vulkan's layouts have no size
} TknBindGroupLayout;

typedef struct TknBindGroup
{
    VkDescriptorPool vkDescriptorPool;
    VkDescriptorSet vkDescriptorSet;
    uint32_t entryCount;
    uint32_t *bindings;
    VkDescriptorType *vkDescriptorTypes;
    void **resourcePtrs;
} TknBindGroup;

typedef struct TknPipeline
{
    VkPipeline vkPipeline;
    VkPipelineLayout vkPipelineLayout;
    uint32_t bindGroupLayoutCount;
} TknPipeline;

typedef struct TknGfx
{
    VkInstance vkInstance;
    VkSurfaceKHR vkSurface;
    VkPhysicalDevice vkPhysicalDevice;
    VkPhysicalDeviceMemoryProperties vkPhysicalDeviceMemoryProperties;
    uint32_t queueFamilyIndex; // Graphics and present
    VkDevice vkDevice;
    VkPhysicalDeviceFeatures vkPhysicalDeviceFeatures; // Those enabled: the texture compressions the GPU has
    VkQueue vkQueue;
    // VK_KHR_dynamic_rendering entry points: MoltenVK devices are Vulkan 1.2, where it is still an extension
    PFN_vkCmdBeginRenderingKHR vkCmdBeginRenderingKHR;
    PFN_vkCmdEndRenderingKHR vkCmdEndRenderingKHR;

    VkSwapchainKHR vkSwapchain;
    VkExtent2D vkExtent; // Frame size: the swapchain and every attachment
    uint32_t swapchainImageCount;
    VkImage *swapchainImages;
    VkImageView *swapchainImageViews;
    VkSemaphore *renderFinishedSemaphores; // One per swapchain image: a presentation may still wait on it
    uint32_t swapchainImageIndex;
    bool swapchainOutOfDate;
    TknAttachment swapchainAttachment; // Points at the acquired swapchain image during a frame

    VkSemaphore imageAvailableSemaphore;
    VkFence frameFence; // Signaled when the submitted frame is done, and while a frame is recorded
    VkCommandPool vkCommandPool;
    VkCommandBuffer vkCommandBuffer;

    TknHashSet attachmentPtrHashSet; // Every attachment but the swapchain's, resized with the frame
    // What the bind groups of a destroyed resource are rebound to. tint declares a depth texture as a plain float image
    // (OpTypeImage Depth 0), so one color image serves every texture binding (WebGPU: one color and one depth texture).
    TknUniformBuffer *pEmptyUniformBuffer;
    TknAttachment emptyAttachment;
    TknSampler *pEmptySampler;
    TknRetiredBuffer *pFirstRetiredBuffer;
    TknBuffer stagingBuffer; // Host-visible: what is written to a device-local buffer or a texture goes through it

    // State of the render pass being recorded
    uint32_t renderPassColorAttachmentCount;
    TknAttachment *renderPassColorAttachmentPtrs[TKN_MAX_COLOR_ATTACHMENT_COUNT];
    TknAttachment *pRenderPassDepthStencilAttachment;
    TknPipeline *pTknPipeline;
    TknBindGroup *bindGroupPtrs[TKN_MAX_BIND_GROUP_COUNT];
    VkPipelineLayout boundVkPipelineLayout; // The layout the bind groups were last bound with
    uint32_t dirtyBindGroupMask; // The groups to bind at the next draw: set since, or the layout changed
} TknGfx;

void tknAssert(bool condition, const char *format, ...);
void *tknMalloc(size_t size);
void *tknCalloc(size_t count, size_t size);
void tknFree(void *pointer);
TknHashSet tknCreateHashSet(void);
void tknDestroyHashSet(TknHashSet tknHashSet);
void tknAddToHashSet(TknHashSet *pTknHashSet, void *pointer);
void tknRemoveFromHashSet(TknHashSet *pTknHashSet, void *pointer);
void tknAssertVkResult(VkResult vkResult);
uint32_t tknGetMemoryTypeIndex(TknGfx *pGfx, uint32_t memoryTypeBits, VkMemoryPropertyFlags vkMemoryPropertyFlags);
VkCommandBuffer tknBeginSingleTimeCommands(TknGfx *pGfx);
void tknEndSingleTimeCommands(TknGfx *pGfx, VkCommandBuffer vkCommandBuffer);
void tknCreateBuffer(TknGfx *pGfx, VkDeviceSize size, VkBufferUsageFlags vkBufferUsageFlags, VkMemoryPropertyFlags vkMemoryPropertyFlags, VkBuffer *pVkBuffer, VkDeviceMemory *pVkDeviceMemory);
void tknGrowBuffer(TknGfx *pGfx, TknBuffer *pTknBuffer, VkBufferUsageFlags vkBufferUsageFlags, bool hostVisible, VkDeviceSize size);
void tknWriteBuffer(TknGfx *pGfx, TknBuffer *pTknBuffer, VkBufferUsageFlags vkBufferUsageFlags, const void *data, VkDeviceSize size);
void tknDestroyBuffer(TknGfx *pGfx, TknBuffer *pTknBuffer);
void *tknGetStagingData(TknGfx *pGfx, VkDeviceSize size);
void tknDestroyRetiredBuffers(TknGfx *pGfx);
// WebGPU frees a destroyed object once the GPU is done with it: this waits for the submitted frame
void tknWaitForFrame(TknGfx *pGfx);

// Writes the elementCount elements at pData, stride bytes each
void tknPackElements(TknFormat *pTknFormat, uint32_t elementCount, const double *values, void *pData);

void tknTransitionAttachment(VkCommandBuffer vkCommandBuffer, TknAttachment *pTknAttachment, VkImageLayout newLayout);
void tknCreateAttachmentImage(TknGfx *pGfx, TknAttachment *pTknAttachment, VkExtent2D vkExtent);
void tknDestroyAttachmentImage(TknGfx *pGfx, TknAttachment *pTknAttachment);

void tknWriteBindGroup(TknGfx *pGfx, TknBindGroup *pTknBindGroup);
void tknUnbindResource(TknGfx *pGfx, TknHashSet *pBindGroupPtrHashSet, void *pResource, void *pEmptyResource);
TknUniformBuffer *tknCreateUniformBuffer(TknGfx *pGfx, TknFormat *pTknFormat, uint32_t size);
void tknDestroyUniformBuffer(TknGfx *pGfx, TknUniformBuffer *pTknUniformBuffer);
TknSampler *tknCreateSampler(TknGfx *pGfx, VkFilter magFilter, VkFilter minFilter, VkSamplerAddressMode addressModeU, VkSamplerAddressMode addressModeV);
void tknDestroySampler(TknGfx *pGfx, TknSampler *pTknSampler);
