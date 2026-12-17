#include "tknGfxInternal.h"

// cullMode and depthCompareFunction are a VkCullModeFlags and a VkCompareOp. The rest is WebGPU's default state:
// triangle list, counter-clockwise front faces, no blending, one sample. The mesh's vertex buffer is bound at binding 0,
// the instance buffer at binding 1.
void *tknCreatePipelinePtr(void *pTknGfx, void *pShader, const char *vertexEntryPoint, const char *fragmentEntryPoint, uint32_t vertexAttributeCount, uint32_t instanceAttributeCount, const uint32_t *attributeLocations, const uint32_t *attributeFormats, const uint32_t *attributeOffsets, uint32_t vertexStride, uint32_t instanceStride, uint32_t bindGroupLayoutCount, void *const *bindGroupLayoutPtrs, uint32_t colorAttachmentCount, void *const *colorAttachmentPtrs, uint32_t cullMode, void *pDepthAttachment, bool depthWriteEnabled, uint32_t depthCompareFunction)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    TknShader *pTknShader = (TknShader *)pShader;
    uint32_t attributeCount = vertexAttributeCount + instanceAttributeCount;
    tknAssert(attributeCount <= TKN_MAX_VERTEX_ATTRIBUTE_COUNT, "%u vertex attributes, at most %u", attributeCount, TKN_MAX_VERTEX_ATTRIBUTE_COUNT);
    // WebGPU rejects a pipeline whose vertex entry point reads a @location none of the attributes provides: so does this
    const SpvReflectEntryPoint *pSpvReflectEntryPoint = spvReflectGetEntryPoint(&pTknShader->spvReflectShaderModule, vertexEntryPoint);
    tknAssert(NULL != pSpvReflectEntryPoint, "No entry point %s", vertexEntryPoint);
    for (uint32_t inputIndex = 0; inputIndex < pSpvReflectEntryPoint->input_variable_count; inputIndex++)
    {
        const SpvReflectInterfaceVariable *pSpvReflectInterfaceVariable = pSpvReflectEntryPoint->input_variables[inputIndex];
        if (pSpvReflectInterfaceVariable->decoration_flags & SPV_REFLECT_DECORATION_BUILT_IN)
        {
            continue;
        }
        uint32_t attributeIndex = 0;
        while (attributeIndex < attributeCount && attributeLocations[attributeIndex] != pSpvReflectInterfaceVariable->location)
        {
            attributeIndex++;
        }
        tknAssert(attributeIndex < attributeCount, "%s reads @location(%u), which no vertex attribute provides", vertexEntryPoint, pSpvReflectInterfaceVariable->location);
    }
    tknAssert(bindGroupLayoutCount <= TKN_MAX_BIND_GROUP_COUNT, "%u bind group layouts, at most %u", bindGroupLayoutCount, TKN_MAX_BIND_GROUP_COUNT);
    tknAssert(colorAttachmentCount <= TKN_MAX_COLOR_ATTACHMENT_COUNT, "%u color attachments, at most %u", colorAttachmentCount, TKN_MAX_COLOR_ATTACHMENT_COUNT);
    TknPipeline *pTknPipeline = tknMalloc(sizeof(TknPipeline));
    pTknPipeline->bindGroupLayoutCount = bindGroupLayoutCount;

    VkDescriptorSetLayout vkDescriptorSetLayouts[TKN_MAX_BIND_GROUP_COUNT];
    for (uint32_t layoutIndex = 0; layoutIndex < bindGroupLayoutCount; layoutIndex++)
    {
        vkDescriptorSetLayouts[layoutIndex] = ((TknBindGroupLayout *)bindGroupLayoutPtrs[layoutIndex])->vkDescriptorSetLayout;
    }
    VkPipelineLayoutCreateInfo vkPipelineLayoutCreateInfo = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .setLayoutCount = bindGroupLayoutCount,
        .pSetLayouts = vkDescriptorSetLayouts,
    };
    tknAssertVkResult(vkCreatePipelineLayout(pGfx->vkDevice, &vkPipelineLayoutCreateInfo, NULL, &pTknPipeline->vkPipelineLayout));

    VkPipelineShaderStageCreateInfo vkPipelineShaderStageCreateInfos[] = {
        {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
            .stage = VK_SHADER_STAGE_VERTEX_BIT,
            .module = pTknShader->vkShaderModule,
            .pName = vertexEntryPoint,
        },
        {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
            .stage = VK_SHADER_STAGE_FRAGMENT_BIT,
            .module = pTknShader->vkShaderModule,
            .pName = fragmentEntryPoint,
        },
    };
    uint32_t vkVertexInputBindingDescriptionCount = 0;
    VkVertexInputBindingDescription vkVertexInputBindingDescriptions[2];
    if (vertexAttributeCount > 0)
    {
        vkVertexInputBindingDescriptions[vkVertexInputBindingDescriptionCount++] = (VkVertexInputBindingDescription){
            .binding = 0,
            .stride = vertexStride,
            .inputRate = VK_VERTEX_INPUT_RATE_VERTEX,
        };
    }
    if (instanceAttributeCount > 0)
    {
        vkVertexInputBindingDescriptions[vkVertexInputBindingDescriptionCount++] = (VkVertexInputBindingDescription){
            .binding = 1,
            .stride = instanceStride,
            .inputRate = VK_VERTEX_INPUT_RATE_INSTANCE,
        };
    }
    VkVertexInputAttributeDescription vkVertexInputAttributeDescriptions[TKN_MAX_VERTEX_ATTRIBUTE_COUNT];
    for (uint32_t attributeIndex = 0; attributeIndex < attributeCount; attributeIndex++)
    {
        vkVertexInputAttributeDescriptions[attributeIndex] = (VkVertexInputAttributeDescription){
            .location = attributeLocations[attributeIndex],
            .binding = attributeIndex < vertexAttributeCount ? 0 : 1,
            .format = (VkFormat)attributeFormats[attributeIndex],
            .offset = attributeOffsets[attributeIndex],
        };
    }
    VkPipelineVertexInputStateCreateInfo vkPipelineVertexInputStateCreateInfo = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
        .vertexBindingDescriptionCount = vkVertexInputBindingDescriptionCount,
        .pVertexBindingDescriptions = vkVertexInputBindingDescriptions,
        .vertexAttributeDescriptionCount = attributeCount,
        .pVertexAttributeDescriptions = vkVertexInputAttributeDescriptions,
    };
    VkPipelineInputAssemblyStateCreateInfo vkPipelineInputAssemblyStateCreateInfo = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
        .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
    };
    // The viewport and the scissor are set by each render pass to the frame size
    VkPipelineViewportStateCreateInfo vkPipelineViewportStateCreateInfo = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
        .viewportCount = 1,
        .scissorCount = 1,
    };
    VkDynamicState vkDynamicStates[] = {
        VK_DYNAMIC_STATE_VIEWPORT,
        VK_DYNAMIC_STATE_SCISSOR,
    };
    VkPipelineDynamicStateCreateInfo vkPipelineDynamicStateCreateInfo = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
        .dynamicStateCount = 2,
        .pDynamicStates = vkDynamicStates,
    };
    // The flipped viewport (tknBeginRenderPassPtr) gives WebGPU's framebuffer coordinates, so the winding matches
    // WebGPU's and counter-clockwise stays the front face
    VkPipelineRasterizationStateCreateInfo vkPipelineRasterizationStateCreateInfo = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
        .polygonMode = VK_POLYGON_MODE_FILL,
        .cullMode = (VkCullModeFlags)cullMode,
        .frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE,
        .lineWidth = 1.0f,
    };
    VkPipelineMultisampleStateCreateInfo vkPipelineMultisampleStateCreateInfo = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
        .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT,
    };
    VkPipelineDepthStencilStateCreateInfo vkPipelineDepthStencilStateCreateInfo = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
        // As Dawn and wgpu: a test that always passes and writes nothing is skipped, sparing the depth reads. Writes
        // need the test enabled, as Vulkan skips them otherwise.
        .depthTestEnable = !(VK_COMPARE_OP_ALWAYS == (VkCompareOp)depthCompareFunction && !depthWriteEnabled),
        .depthWriteEnable = depthWriteEnabled,
        .depthCompareOp = (VkCompareOp)depthCompareFunction,
    };

    VkFormat colorAttachmentFormats[TKN_MAX_COLOR_ATTACHMENT_COUNT];
    VkPipelineColorBlendAttachmentState vkPipelineColorBlendAttachmentStates[TKN_MAX_COLOR_ATTACHMENT_COUNT];
    for (uint32_t attachmentIndex = 0; attachmentIndex < colorAttachmentCount; attachmentIndex++)
    {
        colorAttachmentFormats[attachmentIndex] = ((TknAttachment *)colorAttachmentPtrs[attachmentIndex])->vkFormat;
        vkPipelineColorBlendAttachmentStates[attachmentIndex] = (VkPipelineColorBlendAttachmentState){
            .blendEnable = VK_FALSE,
            .colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT,
        };
    }
    VkPipelineColorBlendStateCreateInfo vkPipelineColorBlendStateCreateInfo = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
        .attachmentCount = colorAttachmentCount,
        .pAttachments = vkPipelineColorBlendAttachmentStates,
    };
    VkPipelineRenderingCreateInfoKHR vkPipelineRenderingCreateInfo = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO_KHR,
        .colorAttachmentCount = colorAttachmentCount,
        .pColorAttachmentFormats = colorAttachmentFormats,
        .depthAttachmentFormat = NULL == pDepthAttachment ? VK_FORMAT_UNDEFINED : ((TknAttachment *)pDepthAttachment)->vkFormat,
    };
    VkGraphicsPipelineCreateInfo vkGraphicsPipelineCreateInfo = {
        .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
        .pNext = &vkPipelineRenderingCreateInfo,
        .stageCount = 2,
        .pStages = vkPipelineShaderStageCreateInfos,
        .pVertexInputState = &vkPipelineVertexInputStateCreateInfo,
        .pInputAssemblyState = &vkPipelineInputAssemblyStateCreateInfo,
        .pViewportState = &vkPipelineViewportStateCreateInfo,
        .pRasterizationState = &vkPipelineRasterizationStateCreateInfo,
        .pMultisampleState = &vkPipelineMultisampleStateCreateInfo,
        .pDepthStencilState = NULL == pDepthAttachment ? NULL : &vkPipelineDepthStencilStateCreateInfo,
        .pColorBlendState = &vkPipelineColorBlendStateCreateInfo,
        .pDynamicState = &vkPipelineDynamicStateCreateInfo,
        .layout = pTknPipeline->vkPipelineLayout,
        .renderPass = VK_NULL_HANDLE,
    };
    tknAssertVkResult(vkCreateGraphicsPipelines(pGfx->vkDevice, VK_NULL_HANDLE, 1, &vkGraphicsPipelineCreateInfo, NULL, &pTknPipeline->vkPipeline));
    return pTknPipeline;
}

void tknDestroyPipelinePtr(void *pTknGfx, void *pPipeline)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    TknPipeline *pTknPipeline = (TknPipeline *)pPipeline;
    tknWaitForFrame(pGfx);
    vkDestroyPipeline(pGfx->vkDevice, pTknPipeline->vkPipeline, NULL);
    vkDestroyPipelineLayout(pGfx->vkDevice, pTknPipeline->vkPipelineLayout, NULL);
    tknFree(pTknPipeline);
}
