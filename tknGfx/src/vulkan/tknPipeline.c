#include "tknGfxInternal.h"

// The vertex format of count values of type, a VkFormat of one 32-bit value: VK_FORMAT_R32G32_SFLOAT for 2 of
// VK_FORMAT_R32_SFLOAT
static VkFormat tknGetVertexFormat(VkFormat type, uint32_t count)
{
    static const VkFormat vertexFormats[][4] = {
        {VK_FORMAT_R32_UINT, VK_FORMAT_R32G32_UINT, VK_FORMAT_R32G32B32_UINT, VK_FORMAT_R32G32B32A32_UINT},
        {VK_FORMAT_R32_SINT, VK_FORMAT_R32G32_SINT, VK_FORMAT_R32G32B32_SINT, VK_FORMAT_R32G32B32A32_SINT},
        {VK_FORMAT_R32_SFLOAT, VK_FORMAT_R32G32_SFLOAT, VK_FORMAT_R32G32B32_SFLOAT, VK_FORMAT_R32G32B32A32_SFLOAT},
    };
    tknAssert(1 <= count && count <= 4, "A vertex attribute of %u values, at most 4", count);
    uint32_t typeIndex = VK_FORMAT_R32_UINT == type ? 0 : (VK_FORMAT_R32_SINT == type ? 1 : 2);
    return vertexFormats[typeIndex][count - 1];
}

// The attributes of the fields of pTknFormat, read from binding, at the @locations from *pAttributeCount on
static void tknAddVertexAttributes(TknFormat *pTknFormat, uint32_t binding, VkVertexInputAttributeDescription *vkVertexInputAttributeDescriptions, uint32_t *pAttributeCount)
{
    uint32_t offset = 0;
    for (uint32_t fieldIndex = 0; fieldIndex < pTknFormat->fieldCount; fieldIndex++)
    {
        uint32_t location = *pAttributeCount;
        tknAssert(location < TKN_MAX_VERTEX_ATTRIBUTE_COUNT, "More than %u vertex attributes", TKN_MAX_VERTEX_ATTRIBUTE_COUNT);
        vkVertexInputAttributeDescriptions[location] = (VkVertexInputAttributeDescription){
            .location = location,
            .binding = binding,
            .format = tknGetVertexFormat(pTknFormat->types[fieldIndex], pTknFormat->counts[fieldIndex]),
            .offset = offset,
        };
        offset += (uint32_t)sizeof(uint32_t) * pTknFormat->counts[fieldIndex];
        (*pAttributeCount)++;
    }
}

// cullMode is a VkCullModeFlags, the compare functions VkCompareOps, stencilPassOperation a VkStencilOp, the blend
// operations and factors VkBlendOps and VkBlendFactors. The rest is WebGPU's default state: triangle list, counter-clockwise front faces, one sample. The mesh's vertex buffer is bound at binding 0,
// the instance buffer at binding 1.
void *tknCreatePipelinePtr(void *pTknGfx, void *pShader, const char *vertexEntryPoint, const char *fragmentEntryPoint, void *pVertexFormat, void *pInstanceFormat, uint32_t bindGroupLayoutCount, void *const *bindGroupLayoutPtrs, uint32_t colorAttachmentCount, void *const *colorAttachmentPtrs, const bool *blendEnableds, const uint32_t *blends, uint32_t cullMode, void *pDepthStencilAttachment, bool depthWriteEnabled, uint32_t depthCompareFunction, uint32_t stencilCompareFunction, uint32_t stencilPassOperation)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    TknShader *pTknShader = (TknShader *)pShader;
    TknFormat *pVertexTknFormat = (TknFormat *)pVertexFormat;
    TknFormat *pInstanceTknFormat = (TknFormat *)pInstanceFormat;
    TknAttachment *pDepthStencilTknAttachment = (TknAttachment *)pDepthStencilAttachment;
    uint32_t attributeCount = 0;
    VkVertexInputAttributeDescription vkVertexInputAttributeDescriptions[TKN_MAX_VERTEX_ATTRIBUTE_COUNT];
    uint32_t vkVertexInputBindingDescriptionCount = 0;
    VkVertexInputBindingDescription vkVertexInputBindingDescriptions[2];
    if (NULL != pVertexTknFormat)
    {
        tknAddVertexAttributes(pVertexTknFormat, 0, vkVertexInputAttributeDescriptions, &attributeCount);
        vkVertexInputBindingDescriptions[vkVertexInputBindingDescriptionCount++] = (VkVertexInputBindingDescription){
            .binding = 0,
            .stride = pVertexTknFormat->stride,
            .inputRate = VK_VERTEX_INPUT_RATE_VERTEX,
        };
    }
    if (NULL != pInstanceTknFormat)
    {
        tknAddVertexAttributes(pInstanceTknFormat, 1, vkVertexInputAttributeDescriptions, &attributeCount);
        vkVertexInputBindingDescriptions[vkVertexInputBindingDescriptionCount++] = (VkVertexInputBindingDescription){
            .binding = 1,
            .stride = pInstanceTknFormat->stride,
            .inputRate = VK_VERTEX_INPUT_RATE_INSTANCE,
        };
    }
    // WebGPU rejects a pipeline whose vertex entry point reads a @location none of the attributes provides, or one of
    // another type (f32, i32 or u32, whatever the counts): so does this. The 32-bit VkFormats go uint, sint, sfloat
    // for each count, so their type is their distance from VK_FORMAT_R32_UINT modulo 3.
    const SpvReflectEntryPoint *pSpvReflectEntryPoint = spvReflectGetEntryPoint(&pTknShader->spvReflectShaderModule, vertexEntryPoint);
    tknAssert(NULL != pSpvReflectEntryPoint, "No entry point %s", vertexEntryPoint);
    for (uint32_t inputIndex = 0; inputIndex < pSpvReflectEntryPoint->input_variable_count; inputIndex++)
    {
        const SpvReflectInterfaceVariable *pSpvReflectInterfaceVariable = pSpvReflectEntryPoint->input_variables[inputIndex];
        if (pSpvReflectInterfaceVariable->decoration_flags & SPV_REFLECT_DECORATION_BUILT_IN)
        {
            continue;
        }
        // The attributes are at @location 0 to attributeCount - 1
        uint32_t location = pSpvReflectInterfaceVariable->location;
        tknAssert(location < attributeCount, "%s reads @location(%u), which no vertex attribute provides", vertexEntryPoint, location);
        VkFormat inputFormat = (VkFormat)pSpvReflectInterfaceVariable->format;
        VkFormat attributeFormat = vkVertexInputAttributeDescriptions[location].format;
        tknAssert(VK_FORMAT_R32_UINT <= inputFormat && inputFormat <= VK_FORMAT_R32G32B32A32_SFLOAT && (inputFormat - VK_FORMAT_R32_UINT) % 3 == (attributeFormat - VK_FORMAT_R32_UINT) % 3,
                  "%s reads @location(%u) as another type than its vertex attribute's", vertexEntryPoint, location);
    }
    tknAssert(bindGroupLayoutCount <= TKN_MAX_BIND_GROUP_COUNT, "%u bind group layouts, at most %u", bindGroupLayoutCount, TKN_MAX_BIND_GROUP_COUNT);
    tknAssert(colorAttachmentCount <= TKN_MAX_COLOR_ATTACHMENT_COUNT, "%u color attachments, at most %u", colorAttachmentCount, TKN_MAX_COLOR_ATTACHMENT_COUNT);
    TknPipeline *pTknPipeline = tknMalloc(sizeof(TknPipeline));
    pTknPipeline->bindGroupLayoutCount = bindGroupLayoutCount;

    VkDescriptorSetLayout vkDescriptorSetLayouts[TKN_MAX_BIND_GROUP_COUNT];
    for (uint32_t layoutIndex = 0; layoutIndex < bindGroupLayoutCount; layoutIndex++)
    {
        pTknPipeline->bindGroupLayoutPtrs[layoutIndex] = (TknBindGroupLayout *)bindGroupLayoutPtrs[layoutIndex];
        vkDescriptorSetLayouts[layoutIndex] = pTknPipeline->bindGroupLayoutPtrs[layoutIndex]->vkDescriptorSetLayout;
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
    // The viewport and the scissor are set by each render pass to the frame size, the stencil reference by
    // tknSetStencilReferencePtr
    VkPipelineViewportStateCreateInfo vkPipelineViewportStateCreateInfo = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
        .viewportCount = 1,
        .scissorCount = 1,
    };
    VkDynamicState vkDynamicStates[] = {
        VK_DYNAMIC_STATE_VIEWPORT,
        VK_DYNAMIC_STATE_SCISSOR,
        VK_DYNAMIC_STATE_STENCIL_REFERENCE,
    };
    VkPipelineDynamicStateCreateInfo vkPipelineDynamicStateCreateInfo = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
        .dynamicStateCount = sizeof(vkDynamicStates) / sizeof(vkDynamicStates[0]),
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
    // A stencil8 attachment may be made of a depth-stencil format (tknCreateAttachmentPtr): only a depth32float one has
    // the depth of WebGPU, the other's depth is left untested, as Dawn does
    VkImageAspectFlags aspectFlags = NULL == pDepthStencilTknAttachment ? 0 : pDepthStencilTknAttachment->vkImageAspectFlags;
    bool hasDepth = NULL != pDepthStencilTknAttachment && VK_FORMAT_D32_SFLOAT == pDepthStencilTknAttachment->vkFormat;
    if (!hasDepth)
    {
        depthWriteEnabled = false;
        depthCompareFunction = VK_COMPARE_OP_ALWAYS;
    }
    if (0 == (aspectFlags & VK_IMAGE_ASPECT_STENCIL_BIT))
    {
        stencilCompareFunction = VK_COMPARE_OP_ALWAYS;
        stencilPassOperation = VK_STENCIL_OP_KEEP;
    }
    VkStencilOpState vkStencilOpState = {
        .failOp = VK_STENCIL_OP_KEEP,
        .passOp = (VkStencilOp)stencilPassOperation,
        .depthFailOp = VK_STENCIL_OP_KEEP,
        .compareOp = (VkCompareOp)stencilCompareFunction,
        .compareMask = 0xFF,
        .writeMask = 0xFF,
    };
    VkPipelineDepthStencilStateCreateInfo vkPipelineDepthStencilStateCreateInfo = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
        // As Dawn and wgpu: a test that always passes and writes nothing is skipped, sparing the reads. Writes need the
        // test enabled, as Vulkan skips them otherwise.
        .depthTestEnable = !(VK_COMPARE_OP_ALWAYS == (VkCompareOp)depthCompareFunction && !depthWriteEnabled),
        .depthWriteEnable = depthWriteEnabled,
        .depthCompareOp = (VkCompareOp)depthCompareFunction,
        .stencilTestEnable = !(VK_COMPARE_OP_ALWAYS == (VkCompareOp)stencilCompareFunction && VK_STENCIL_OP_KEEP == (VkStencilOp)stencilPassOperation),
        .front = vkStencilOpState,
        .back = vkStencilOpState,
    };

    VkFormat colorAttachmentFormats[TKN_MAX_COLOR_ATTACHMENT_COUNT];
    VkPipelineColorBlendAttachmentState vkPipelineColorBlendAttachmentStates[TKN_MAX_COLOR_ATTACHMENT_COUNT];
    for (uint32_t attachmentIndex = 0; attachmentIndex < colorAttachmentCount; attachmentIndex++)
    {
        colorAttachmentFormats[attachmentIndex] = ((TknAttachment *)colorAttachmentPtrs[attachmentIndex])->vkFormat;
        const uint32_t *blend = &blends[6 * attachmentIndex];
        vkPipelineColorBlendAttachmentStates[attachmentIndex] = (VkPipelineColorBlendAttachmentState){
            .blendEnable = blendEnableds[attachmentIndex],
            .srcColorBlendFactor = (VkBlendFactor)blend[1],
            .dstColorBlendFactor = (VkBlendFactor)blend[2],
            .colorBlendOp = (VkBlendOp)blend[0],
            .srcAlphaBlendFactor = (VkBlendFactor)blend[4],
            .dstAlphaBlendFactor = (VkBlendFactor)blend[5],
            .alphaBlendOp = (VkBlendOp)blend[3],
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
        .depthAttachmentFormat = (aspectFlags & VK_IMAGE_ASPECT_DEPTH_BIT) ? pDepthStencilTknAttachment->vkFormat : VK_FORMAT_UNDEFINED,
        .stencilAttachmentFormat = (aspectFlags & VK_IMAGE_ASPECT_STENCIL_BIT) ? pDepthStencilTknAttachment->vkFormat : VK_FORMAT_UNDEFINED,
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
        .pDepthStencilState = NULL == pDepthStencilTknAttachment ? NULL : &vkPipelineDepthStencilStateCreateInfo,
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
