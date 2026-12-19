#include "tknGfxInternal.h"

// magFilter and minFilter are VkFilters, addressModeU and addressModeV VkSamplerAddressModes. WebGPU's defaults for the
// rest, as Dawn maps them: no mipmaps to filter, w clamped to the edge, no anisotropy, no compare
void *tknCreateSamplerPtr(void *pTknGfx, uint32_t magFilter, uint32_t minFilter, uint32_t addressModeU, uint32_t addressModeV)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    TknSampler *pTknSampler = tknMalloc(sizeof(TknSampler));
    VkSamplerCreateInfo vkSamplerCreateInfo = {
        .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
        .magFilter = (VkFilter)magFilter,
        .minFilter = (VkFilter)minFilter,
        .mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST,
        .addressModeU = (VkSamplerAddressMode)addressModeU,
        .addressModeV = (VkSamplerAddressMode)addressModeV,
        .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        .mipLodBias = 0.0f,
        .anisotropyEnable = VK_FALSE,
        .maxAnisotropy = 1.0f,
        .compareEnable = VK_FALSE,
        .compareOp = VK_COMPARE_OP_NEVER,
        .minLod = 0.0f,
        .maxLod = 32.0f,
        .borderColor = VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK,
        .unnormalizedCoordinates = VK_FALSE,
    };
    tknAssertVkResult(vkCreateSampler(pGfx->vkDevice, &vkSamplerCreateInfo, NULL, &pTknSampler->vkSampler));
    return pTknSampler;
}

void tknDestroySamplerPtr(void *pTknGfx, void *pSampler)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    TknSampler *pTknSampler = (TknSampler *)pSampler;
    tknWaitForFrame(pGfx);
    vkDestroySampler(pGfx->vkDevice, pTknSampler->vkSampler, NULL);
    tknFree(pTknSampler);
}
