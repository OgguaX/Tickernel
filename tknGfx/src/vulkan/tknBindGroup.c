#include "tknGfxInternal.h"

// Reflected from the SPIR-V. The layout merges every entry point of every shader: a binding is visible to each stage
// that uses it, and a uniform buffer needs the size of the largest block read from it.
void *tknCreateBindGroupLayoutPtr(void *pTknGfx, uint32_t shaderCount, void *const *shaderPtrs, uint32_t group)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    uint32_t entryCount = 0;
    uint32_t bindings[TKN_MAX_BINDING_COUNT];
    VkDescriptorType vkDescriptorTypes[TKN_MAX_BINDING_COUNT];
    uint32_t minBindingSizes[TKN_MAX_BINDING_COUNT];
    VkShaderStageFlags vkShaderStageFlags[TKN_MAX_BINDING_COUNT];
    for (uint32_t shaderIndex = 0; shaderIndex < shaderCount; shaderIndex++)
    {
        SpvReflectShaderModule *pSpvReflectShaderModule = &((TknShader *)shaderPtrs[shaderIndex])->spvReflectShaderModule;
        for (uint32_t entryPointIndex = 0; entryPointIndex < pSpvReflectShaderModule->entry_point_count; entryPointIndex++)
        {
            SpvReflectEntryPoint *pSpvReflectEntryPoint = &pSpvReflectShaderModule->entry_points[entryPointIndex];
            for (uint32_t setIndex = 0; setIndex < pSpvReflectEntryPoint->descriptor_set_count; setIndex++)
            {
                SpvReflectDescriptorSet *pSpvReflectDescriptorSet = &pSpvReflectEntryPoint->descriptor_sets[setIndex];
                if (group != pSpvReflectDescriptorSet->set)
                {
                    continue;
                }
                for (uint32_t bindingIndex = 0; bindingIndex < pSpvReflectDescriptorSet->binding_count; bindingIndex++)
                {
                    SpvReflectDescriptorBinding *pSpvReflectDescriptorBinding = pSpvReflectDescriptorSet->bindings[bindingIndex];
                    VkDescriptorType vkDescriptorType = (VkDescriptorType)pSpvReflectDescriptorBinding->descriptor_type;
                    uint32_t entryIndex = 0;
                    while (entryIndex < entryCount && bindings[entryIndex] != pSpvReflectDescriptorBinding->binding)
                    {
                        entryIndex++;
                    }
                    if (entryIndex == entryCount)
                    {
                        tknAssert(entryCount < TKN_MAX_BINDING_COUNT, "Group %u has more than %u bindings", group, TKN_MAX_BINDING_COUNT);
                        tknAssert(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER == vkDescriptorType || VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE == vkDescriptorType || VK_DESCRIPTOR_TYPE_SAMPLER == vkDescriptorType,
                                  "Binding %u of group %u is neither a uniform buffer, a texture nor a sampler", pSpvReflectDescriptorBinding->binding, group);
                        bindings[entryIndex] = pSpvReflectDescriptorBinding->binding;
                        vkDescriptorTypes[entryIndex] = vkDescriptorType;
                        minBindingSizes[entryIndex] = 0;
                        vkShaderStageFlags[entryIndex] = 0;
                        entryCount++;
                    }
                    else
                    {
                        tknAssert(vkDescriptorTypes[entryIndex] == vkDescriptorType, "Binding %u of group %u has different types in the shaders", bindings[entryIndex], group);
                    }
                    vkShaderStageFlags[entryIndex] |= (VkShaderStageFlags)pSpvReflectEntryPoint->shader_stage;
                    // The block as the SPIR-V lays it out: tint reads uniforms as whole vec4s, so WGSL's size rounded up to 16
                    if (VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER == vkDescriptorType && pSpvReflectDescriptorBinding->block.padded_size > minBindingSizes[entryIndex])
                    {
                        minBindingSizes[entryIndex] = pSpvReflectDescriptorBinding->block.padded_size;
                    }
                }
            }
        }
    }
    for (uint32_t entryIndex = 0; entryIndex < entryCount; entryIndex++)
    {
        tknAssert(minBindingSizes[entryIndex] <= TKN_MAX_UNIFORM_BINDING_SIZE, "Binding %u of group %u reads %u bytes, more than %u",
                  bindings[entryIndex], group, minBindingSizes[entryIndex], TKN_MAX_UNIFORM_BINDING_SIZE);
    }
    TknBindGroupLayout *pTknBindGroupLayout = tknMalloc(sizeof(TknBindGroupLayout));
    pTknBindGroupLayout->entryCount = entryCount;
    pTknBindGroupLayout->bindings = tknMalloc(sizeof(uint32_t) * entryCount);
    pTknBindGroupLayout->vkDescriptorTypes = tknMalloc(sizeof(VkDescriptorType) * entryCount);
    pTknBindGroupLayout->minBindingSizes = tknMalloc(sizeof(uint32_t) * entryCount);
    VkDescriptorSetLayoutBinding vkDescriptorSetLayoutBindings[TKN_MAX_BINDING_COUNT];
    for (uint32_t entryIndex = 0; entryIndex < entryCount; entryIndex++)
    {
        pTknBindGroupLayout->bindings[entryIndex] = bindings[entryIndex];
        pTknBindGroupLayout->vkDescriptorTypes[entryIndex] = vkDescriptorTypes[entryIndex];
        pTknBindGroupLayout->minBindingSizes[entryIndex] = minBindingSizes[entryIndex];
        vkDescriptorSetLayoutBindings[entryIndex] = (VkDescriptorSetLayoutBinding){
            .binding = bindings[entryIndex],
            .descriptorType = vkDescriptorTypes[entryIndex],
            .descriptorCount = 1,
            .stageFlags = vkShaderStageFlags[entryIndex],
            .pImmutableSamplers = NULL,
        };
    }
    VkDescriptorSetLayoutCreateInfo vkDescriptorSetLayoutCreateInfo = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .bindingCount = entryCount,
        .pBindings = vkDescriptorSetLayoutBindings,
    };
    tknAssertVkResult(vkCreateDescriptorSetLayout(pGfx->vkDevice, &vkDescriptorSetLayoutCreateInfo, NULL, &pTknBindGroupLayout->vkDescriptorSetLayout));
    return pTknBindGroupLayout;
}

void tknDestroyBindGroupLayoutPtr(void *pTknGfx, void *pBindGroupLayout)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    TknBindGroupLayout *pTknBindGroupLayout = (TknBindGroupLayout *)pBindGroupLayout;
    vkDestroyDescriptorSetLayout(pGfx->vkDevice, pTknBindGroupLayout->vkDescriptorSetLayout, NULL);
    tknFree(pTknBindGroupLayout->bindings);
    tknFree(pTknBindGroupLayout->vkDescriptorTypes);
    tknFree(pTknBindGroupLayout->minBindingSizes);
    tknFree(pTknBindGroupLayout);
}

// Points every descriptor at its resource's current buffer, image view or sampler
void tknWriteBindGroup(TknGfx *pGfx, TknBindGroup *pTknBindGroup)
{
    uint32_t entryCount = pTknBindGroup->entryCount;
    VkWriteDescriptorSet *vkWriteDescriptorSets = tknMalloc(sizeof(VkWriteDescriptorSet) * entryCount);
    VkDescriptorBufferInfo *vkDescriptorBufferInfos = tknMalloc(sizeof(VkDescriptorBufferInfo) * entryCount);
    VkDescriptorImageInfo *vkDescriptorImageInfos = tknMalloc(sizeof(VkDescriptorImageInfo) * entryCount);
    for (uint32_t entryIndex = 0; entryIndex < entryCount; entryIndex++)
    {
        vkWriteDescriptorSets[entryIndex] = (VkWriteDescriptorSet){
            .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
            .dstSet = pTknBindGroup->vkDescriptorSet,
            .dstBinding = pTknBindGroup->bindings[entryIndex],
            .dstArrayElement = 0,
            .descriptorCount = 1,
            .descriptorType = pTknBindGroup->vkDescriptorTypes[entryIndex],
        };
        if (VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER == pTknBindGroup->vkDescriptorTypes[entryIndex])
        {
            TknUniformBuffer *pTknUniformBuffer = (TknUniformBuffer *)pTknBindGroup->resourcePtrs[entryIndex];
            vkDescriptorBufferInfos[entryIndex] = (VkDescriptorBufferInfo){
                .buffer = pTknUniformBuffer->vkBuffer,
                .offset = 0,
                .range = pTknUniformBuffer->size,
            };
            vkWriteDescriptorSets[entryIndex].pBufferInfo = &vkDescriptorBufferInfos[entryIndex];
        }
        else if (VK_DESCRIPTOR_TYPE_SAMPLER == pTknBindGroup->vkDescriptorTypes[entryIndex])
        {
            vkDescriptorImageInfos[entryIndex] = (VkDescriptorImageInfo){
                .sampler = ((TknSampler *)pTknBindGroup->resourcePtrs[entryIndex])->vkSampler,
            };
            vkWriteDescriptorSets[entryIndex].pImageInfo = &vkDescriptorImageInfos[entryIndex];
        }
        else
        {
            // Outside render passes attachments are always in this layout
            TknAttachment *pTknAttachment = (TknAttachment *)pTknBindGroup->resourcePtrs[entryIndex];
            vkDescriptorImageInfos[entryIndex] = (VkDescriptorImageInfo){
                .sampler = VK_NULL_HANDLE,
                .imageView = pTknAttachment->vkImageView,
                .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            };
            vkWriteDescriptorSets[entryIndex].pImageInfo = &vkDescriptorImageInfos[entryIndex];
        }
    }
    vkUpdateDescriptorSets(pGfx->vkDevice, entryCount, vkWriteDescriptorSets, 0, NULL);
    tknFree(vkWriteDescriptorSets);
    tknFree(vkDescriptorBufferInfos);
    tknFree(vkDescriptorImageInfos);
}

// The set of the bind groups that use the resource of the entry
static TknHashSet *tknGetBindGroupPtrHashSet(TknBindGroup *pTknBindGroup, uint32_t entryIndex)
{
    void *pResource = pTknBindGroup->resourcePtrs[entryIndex];
    if (VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER == pTknBindGroup->vkDescriptorTypes[entryIndex])
    {
        return &((TknUniformBuffer *)pResource)->bindGroupPtrHashSet;
    }
    if (VK_DESCRIPTOR_TYPE_SAMPLER == pTknBindGroup->vkDescriptorTypes[entryIndex])
    {
        return &((TknSampler *)pResource)->bindGroupPtrHashSet;
    }
    return &((TknAttachment *)pResource)->bindGroupPtrHashSet;
}

// Rebinds every entry of the bind groups that use pResource to pEmptyResource, for pResource to be destroyed
void tknUnbindResource(TknGfx *pGfx, TknHashSet *pBindGroupPtrHashSet, void *pResource, void *pEmptyResource)
{
    for (uint32_t nodeIndex = 0; nodeIndex < pBindGroupPtrHashSet->capacity; nodeIndex++)
    {
        for (TknListNode *pNode = pBindGroupPtrHashSet->nodePtrs[nodeIndex]; NULL != pNode; pNode = pNode->pNextNode)
        {
            TknBindGroup *pTknBindGroup = (TknBindGroup *)pNode->pointer;
            for (uint32_t entryIndex = 0; entryIndex < pTknBindGroup->entryCount; entryIndex++)
            {
                if (pResource == pTknBindGroup->resourcePtrs[entryIndex])
                {
                    pTknBindGroup->resourcePtrs[entryIndex] = pEmptyResource;
                    tknAddToHashSet(tknGetBindGroupPtrHashSet(pTknBindGroup, entryIndex), pTknBindGroup);
                }
            }
            tknWriteBindGroup(pGfx, pTknBindGroup);
        }
    }
}

void *tknCreateBindGroupPtr(void *pTknGfx, void *pBindGroupLayout, uint32_t entryCount, const uint32_t *bindings, void *const *resourcePtrs)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    TknBindGroupLayout *pTknBindGroupLayout = (TknBindGroupLayout *)pBindGroupLayout;
    TknBindGroup *pTknBindGroup = tknMalloc(sizeof(TknBindGroup));
    pTknBindGroup->entryCount = entryCount;
    pTknBindGroup->bindings = tknMalloc(sizeof(uint32_t) * entryCount);
    pTknBindGroup->vkDescriptorTypes = tknMalloc(sizeof(VkDescriptorType) * entryCount);
    pTknBindGroup->resourcePtrs = tknMalloc(sizeof(void *) * entryCount);
    // One descriptor per entry; the pool adds up the sizes of entries of the same type
    VkDescriptorPoolSize *vkDescriptorPoolSizes = tknMalloc(sizeof(VkDescriptorPoolSize) * entryCount);
    for (uint32_t entryIndex = 0; entryIndex < entryCount; entryIndex++)
    {
        uint32_t layoutEntryIndex = 0;
        while (pTknBindGroupLayout->bindings[layoutEntryIndex] != bindings[entryIndex])
        {
            layoutEntryIndex++;
        }
        pTknBindGroup->bindings[entryIndex] = bindings[entryIndex];
        pTknBindGroup->vkDescriptorTypes[entryIndex] = pTknBindGroupLayout->vkDescriptorTypes[layoutEntryIndex];
        pTknBindGroup->resourcePtrs[entryIndex] = resourcePtrs[entryIndex];
        tknAddToHashSet(tknGetBindGroupPtrHashSet(pTknBindGroup, entryIndex), pTknBindGroup);
        if (VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER == pTknBindGroup->vkDescriptorTypes[entryIndex])
        {
            uint32_t size = ((TknUniformBuffer *)resourcePtrs[entryIndex])->size;
            tknAssert(size >= pTknBindGroupLayout->minBindingSizes[layoutEntryIndex], "Uniform buffer of %u bytes at binding %u, the shaders read %u",
                      size, bindings[entryIndex], pTknBindGroupLayout->minBindingSizes[layoutEntryIndex]);
        }
        vkDescriptorPoolSizes[entryIndex] = (VkDescriptorPoolSize){
            .type = pTknBindGroup->vkDescriptorTypes[entryIndex],
            .descriptorCount = 1,
        };
    }
    VkDescriptorPoolCreateInfo vkDescriptorPoolCreateInfo = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
        .maxSets = 1,
        .poolSizeCount = entryCount,
        .pPoolSizes = vkDescriptorPoolSizes,
    };
    tknAssertVkResult(vkCreateDescriptorPool(pGfx->vkDevice, &vkDescriptorPoolCreateInfo, NULL, &pTknBindGroup->vkDescriptorPool));
    tknFree(vkDescriptorPoolSizes);
    VkDescriptorSetAllocateInfo vkDescriptorSetAllocateInfo = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
        .descriptorPool = pTknBindGroup->vkDescriptorPool,
        .descriptorSetCount = 1,
        .pSetLayouts = &pTknBindGroupLayout->vkDescriptorSetLayout,
    };
    tknAssertVkResult(vkAllocateDescriptorSets(pGfx->vkDevice, &vkDescriptorSetAllocateInfo, &pTknBindGroup->vkDescriptorSet));
    tknWriteBindGroup(pGfx, pTknBindGroup);
    return pTknBindGroup;
}

void tknDestroyBindGroupPtr(void *pTknGfx, void *pBindGroup)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    TknBindGroup *pTknBindGroup = (TknBindGroup *)pBindGroup;
    tknWaitForFrame(pGfx);
    for (uint32_t entryIndex = 0; entryIndex < pTknBindGroup->entryCount; entryIndex++)
    {
        tknRemoveFromHashSet(tknGetBindGroupPtrHashSet(pTknBindGroup, entryIndex), pTknBindGroup);
    }
    vkDestroyDescriptorPool(pGfx->vkDevice, pTknBindGroup->vkDescriptorPool, NULL);
    tknFree(pTknBindGroup->bindings);
    tknFree(pTknBindGroup->vkDescriptorTypes);
    tknFree(pTknBindGroup->resourcePtrs);
    tknFree(pTknBindGroup);
}
