#include "tknGfxInternal.h"

// loadOps and storeOps are VkAttachmentLoadOp and VkAttachmentStoreOp values
void tknBeginRenderPassPtr(void *pTknGfx, uint32_t colorAttachmentCount, void *const *colorAttachmentPtrs, const uint32_t *colorLoadOps, const uint32_t *colorStoreOps, const float *clearColors, void *pDepthAttachment, uint32_t depthLoadOp, uint32_t depthStoreOp, float depthClearValue)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    VkCommandBuffer vkCommandBuffer = pGfx->vkCommandBuffer;
    tknAssert(colorAttachmentCount <= TKN_MAX_COLOR_ATTACHMENT_COUNT, "%u color attachments, at most %u", colorAttachmentCount, TKN_MAX_COLOR_ATTACHMENT_COUNT);

    VkRenderingAttachmentInfoKHR colorAttachmentInfos[TKN_MAX_COLOR_ATTACHMENT_COUNT];
    for (uint32_t attachmentIndex = 0; attachmentIndex < colorAttachmentCount; attachmentIndex++)
    {
        TknAttachment *pTknAttachment = (TknAttachment *)colorAttachmentPtrs[attachmentIndex];
        tknTransitionAttachment(vkCommandBuffer, pTknAttachment, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        pGfx->renderPassColorAttachmentPtrs[attachmentIndex] = pTknAttachment;
        const float *clearColor = clearColors + attachmentIndex * 4;
        colorAttachmentInfos[attachmentIndex] = (VkRenderingAttachmentInfoKHR){
            .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO_KHR,
            .imageView = pTknAttachment->vkImageView,
            .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            .resolveMode = VK_RESOLVE_MODE_NONE,
            .loadOp = (VkAttachmentLoadOp)colorLoadOps[attachmentIndex],
            .storeOp = (VkAttachmentStoreOp)colorStoreOps[attachmentIndex],
            .clearValue.color.float32 = {clearColor[0], clearColor[1], clearColor[2], clearColor[3]},
        };
    }
    pGfx->renderPassColorAttachmentCount = colorAttachmentCount;

    TknAttachment *pTknDepthAttachment = (TknAttachment *)pDepthAttachment;
    VkRenderingAttachmentInfoKHR depthAttachmentInfo;
    if (NULL != pTknDepthAttachment)
    {
        tknTransitionAttachment(vkCommandBuffer, pTknDepthAttachment, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);
        depthAttachmentInfo = (VkRenderingAttachmentInfoKHR){
            .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO_KHR,
            .imageView = pTknDepthAttachment->vkImageView,
            .imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
            .resolveMode = VK_RESOLVE_MODE_NONE,
            .loadOp = (VkAttachmentLoadOp)depthLoadOp,
            .storeOp = (VkAttachmentStoreOp)depthStoreOp,
            .clearValue.depthStencil.depth = depthClearValue,
        };
    }
    pGfx->pRenderPassDepthAttachment = pTknDepthAttachment;

    VkRenderingInfoKHR vkRenderingInfo = {
        .sType = VK_STRUCTURE_TYPE_RENDERING_INFO_KHR,
        .renderArea = {
            .offset = {0, 0},
            .extent = pGfx->vkExtent,
        },
        .layerCount = 1,
        .colorAttachmentCount = colorAttachmentCount,
        .pColorAttachments = colorAttachmentInfos,
        .pDepthAttachment = NULL == pTknDepthAttachment ? NULL : &depthAttachmentInfo,
    };
    pGfx->vkCmdBeginRenderingKHR(vkCommandBuffer, &vkRenderingInfo);

    // WebGPU's defaults: the viewport and the scissor cover the whole frame. WebGPU's clip space has y up and Vulkan's
    // y down: a negative height flips it (as Dawn does), so tint's SPIR-V renders the same image as the WGSL on the Web
    VkViewport vkViewport = {
        .x = 0.0f,
        .y = (float)pGfx->vkExtent.height,
        .width = (float)pGfx->vkExtent.width,
        .height = -(float)pGfx->vkExtent.height,
        .minDepth = 0.0f,
        .maxDepth = 1.0f,
    };
    vkCmdSetViewport(vkCommandBuffer, 0, 1, &vkViewport);
    VkRect2D scissor = {
        .offset = {0, 0},
        .extent = pGfx->vkExtent,
    };
    vkCmdSetScissor(vkCommandBuffer, 0, 1, &scissor);

    // In WebGPU the pipeline and the bind groups are set per render pass
    pGfx->pTknPipeline = NULL;
    memset(pGfx->bindGroupPtrs, 0, sizeof(pGfx->bindGroupPtrs));
}

// Any later render pass may sample an attachment, so it goes back to the sampled layout. The swapchain cannot be sampled:
// it stays a color attachment until tknEndFramePtr presents it.
void tknEndRenderPassPtr(void *pTknGfx)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    VkCommandBuffer vkCommandBuffer = pGfx->vkCommandBuffer;
    pGfx->vkCmdEndRenderingKHR(vkCommandBuffer);
    for (uint32_t attachmentIndex = 0; attachmentIndex < pGfx->renderPassColorAttachmentCount; attachmentIndex++)
    {
        TknAttachment *pTknAttachment = pGfx->renderPassColorAttachmentPtrs[attachmentIndex];
        if (&pGfx->swapchainAttachment != pTknAttachment)
        {
            tknTransitionAttachment(vkCommandBuffer, pTknAttachment, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        }
    }
    if (NULL != pGfx->pRenderPassDepthAttachment)
    {
        tknTransitionAttachment(vkCommandBuffer, pGfx->pRenderPassDepthAttachment, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
}

void tknSetPipelinePtr(void *pTknGfx, void *pPipeline)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    pGfx->pTknPipeline = (TknPipeline *)pPipeline;
    vkCmdBindPipeline(pGfx->vkCommandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pGfx->pTknPipeline->vkPipeline);
}

// WebGPU allows a bind group to be set before the pipeline, so it is bound at the next draw, with that pipeline's layout
void tknSetBindGroupPtr(void *pTknGfx, uint32_t groupIndex, void *pBindGroup)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    tknAssert(groupIndex < TKN_MAX_BIND_GROUP_COUNT, "Bind group index %u, at most %u", groupIndex, TKN_MAX_BIND_GROUP_COUNT - 1);
    pGfx->bindGroupPtrs[groupIndex] = (TknBindGroup *)pBindGroup;
}

static void tknBindBindGroups(TknGfx *pGfx)
{
    TknPipeline *pTknPipeline = pGfx->pTknPipeline;
    for (uint32_t groupIndex = 0; groupIndex < pTknPipeline->bindGroupLayoutCount; groupIndex++)
    {
        vkCmdBindDescriptorSets(pGfx->vkCommandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pTknPipeline->vkPipelineLayout,
                                groupIndex, 1, &pGfx->bindGroupPtrs[groupIndex]->vkDescriptorSet, 0, NULL);
    }
}

void tknDrawPtr(void *pTknGfx, uint32_t vertexCount, uint32_t instanceCount)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    tknBindBindGroups(pGfx);
    vkCmdDraw(pGfx->vkCommandBuffer, vertexCount, instanceCount, 0, 0);
}

void tknDrawMeshPtr(void *pTknGfx, void *pMesh, void *pInstance)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    TknMesh *pTknMesh = (TknMesh *)pMesh;
    TknInstance *pTknInstance = (TknInstance *)pInstance;
    uint32_t instanceCount = NULL == pTknInstance ? 1 : pTknInstance->instanceCount;
    // An empty mesh or instance buffer may have no buffer yet: there is nothing to draw
    if (0 == pTknMesh->indexCount || 0 == instanceCount)
    {
        return;
    }
    tknBindBindGroups(pGfx);
    VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(pGfx->vkCommandBuffer, 0, 1, &pTknMesh->vertexBuffer.vkBuffer, &offset);
    if (NULL != pTknInstance)
    {
        vkCmdBindVertexBuffers(pGfx->vkCommandBuffer, 1, 1, &pTknInstance->buffer.vkBuffer, &offset);
    }
    vkCmdBindIndexBuffer(pGfx->vkCommandBuffer, pTknMesh->indexBuffer.vkBuffer, 0, pTknMesh->vkIndexType);
    vkCmdDrawIndexed(pGfx->vkCommandBuffer, pTknMesh->indexCount, instanceCount, 0, 0, 0);
}
