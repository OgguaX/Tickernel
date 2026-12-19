#pragma once
#include <vulkan/vulkan.h>
#include <spirv_reflect.h>
#include "tknCore.h"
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
    VkImageLayout vkImageLayout; // Recorded layout, updated by tknTransitionAttachment
    TknHashSet bindGroupPtrHashSet; // The bind groups that sample it: rewritten when it is resized, destroyed before it
} TknAttachment;

// The types are VkFormats of one 32-bit value: VK_FORMAT_R32_UINT, VK_FORMAT_R32_SINT or VK_FORMAT_R32_SFLOAT
typedef struct TknFormat
{
    uint32_t fieldCount;
    VkFormat *types;
    uint32_t *counts;
    uint32_t stride; // The size of an element: 4 bytes a value
} TknFormat;

// Host-visible and mapped for its whole life, or device-local and written by uploads (tknWriteBuffer). One that grows is
// replaced by a larger one (tknGrowBuffer).
typedef struct TknBuffer
{
    VkBuffer vkBuffer; // VK_NULL_HANDLE until the first write
    VkDeviceMemory vkDeviceMemory;
    VkDeviceSize capacity;
    void *pMappedData; // Host-visible buffers only
} TknBuffer;

// Host-visible: an update is a copy into it
typedef struct TknUniformBuffer
{
    TknFormat *pTknFormat;
    TknBuffer buffer; // Of capacity the size of the WGSL struct
} TknUniformBuffer;

// Device-local: written through a staging buffer, as it changes rarely
typedef struct TknMesh
{
    TknFormat *pTknFormat;
    TknBuffer vertexBuffer;
    TknBuffer indexBuffer;
    VkIndexType vkIndexType;
    uint32_t indexCount;
} TknMesh;

// Host-visible: packed straight into, as it may change every frame
typedef struct TknInstance
{
    TknFormat *pTknFormat;
    TknBuffer buffer;
    uint32_t instanceCount;
} TknInstance;

typedef struct TknSampler
{
    VkSampler vkSampler;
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
    TknBindGroupLayout *bindGroupLayoutPtrs[TKN_MAX_BIND_GROUP_COUNT];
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
    VkExtent2D requestedExtent; // The size last asked for, which vkExtent is within the surface's limits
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
    // The copies and clears of writes and creations, as Dawn's pending commands: submitted before the frame's commands,
    // or alone and waited for by tknFlushUploads. They read the staging buffer from stagingOffset down.
    VkCommandBuffer uploadVkCommandBuffer;
    bool uploadRecording;

    TknHashSet attachmentPtrHashSet; // Every attachment but the swapchain's, resized with the frame
    TknDynamicArray retiredBufferArray; // Of TknBuffer: replaced, destroyed once no submitted work can use them
    TknBuffer stagingBuffer; // Host-visible: what is written to a device-local buffer or a texture goes through it
    VkDeviceSize stagingOffset; // Where the next write goes: the uploads not yet done read below it

    // State of the render pass being recorded
    uint32_t renderPassColorAttachmentCount;
    TknAttachment *renderPassColorAttachmentPtrs[TKN_MAX_COLOR_ATTACHMENT_COUNT];
    TknAttachment *pRenderPassDepthStencilAttachment;
    TknPipeline *pTknPipeline;
    TknBindGroup *bindGroupPtrs[TKN_MAX_BIND_GROUP_COUNT];
    TknBindGroupLayout *boundBindGroupLayoutPtrs[TKN_MAX_BIND_GROUP_COUNT]; // The layouts the groups were bound with, NULL if disturbed
    uint32_t dirtyBindGroupMask; // The groups to bind at the next draw: set since, or bound with another layout
} TknGfx;

void tknAssertVkResult(VkResult vkResult);
uint32_t tknGetMemoryTypeIndex(TknGfx *pGfx, uint32_t memoryTypeBits, VkMemoryPropertyFlags vkMemoryPropertyFlags);
VkCommandBuffer tknGetUploadCommandBuffer(TknGfx *pGfx);
void tknCreateBuffer(TknGfx *pGfx, TknBuffer *pTknBuffer, VkDeviceSize capacity, VkBufferUsageFlags vkBufferUsageFlags, bool hostVisible);
void tknGrowBuffer(TknGfx *pGfx, TknBuffer *pTknBuffer, VkBufferUsageFlags vkBufferUsageFlags, bool hostVisible, VkDeviceSize size);
void tknWriteBuffer(TknGfx *pGfx, TknBuffer *pTknBuffer, VkBufferUsageFlags vkBufferUsageFlags, const void *data, VkDeviceSize size);
void tknDestroyBuffer(TknGfx *pGfx, TknBuffer *pTknBuffer);
void *tknAllocateStaging(TknGfx *pGfx, VkDeviceSize size, VkDeviceSize *pOffset);
void tknDestroyRetiredBuffers(TknGfx *pGfx);
// The submitted frame may still use what is destroyed: this waits for it
void tknWaitForFrame(TknGfx *pGfx);
// WebGPU frees a destroyed object once the GPU is done with it: this waits for the submitted frame and the uploads
void tknWaitForGpu(TknGfx *pGfx);

// Writes the elementCount elements at pData, stride bytes each
void tknPackElements(TknFormat *pTknFormat, uint32_t elementCount, const double *values, void *pData);

void tknTransitionAttachment(VkCommandBuffer vkCommandBuffer, TknAttachment *pTknAttachment, VkImageLayout newLayout);
VkImageSubresourceRange tknGetSubresourceRange(VkImageAspectFlags vkImageAspectFlags);
void tknCreateAttachmentImage(TknGfx *pGfx, TknAttachment *pTknAttachment, VkExtent2D vkExtent);
void tknDestroyAttachmentImage(TknGfx *pGfx, TknAttachment *pTknAttachment);

void tknWriteBindGroup(TknGfx *pGfx, TknBindGroup *pTknBindGroup);
