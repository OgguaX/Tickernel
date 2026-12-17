#include "tknGfxInternal.h"

// Vulkan runs the SPIR-V (compiled from the WGSL by tint, every entry point in one module, see CMakeLists.txt) and
// reflects it for the bind group layouts and the pipelines.
const char *tknGetShaderFormat(void)
{
    return "spv";
}

void *tknCreateShaderPtr(void *pTknGfx, const void *code, uint32_t codeSize)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    TknShader *pTknShader = tknMalloc(sizeof(TknShader));
    tknAssert(SPV_REFLECT_RESULT_SUCCESS == spvReflectCreateShaderModule(codeSize, code, &pTknShader->spvReflectShaderModule), "Failed to reflect the SPIR-V");
    VkShaderModuleCreateInfo vkShaderModuleCreateInfo = {
        .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .codeSize = codeSize,
        .pCode = code,
    };
    tknAssertVkResult(vkCreateShaderModule(pGfx->vkDevice, &vkShaderModuleCreateInfo, NULL, &pTknShader->vkShaderModule));
    return pTknShader;
}

// Pipelines keep their own copy of the code: the shader can go as soon as they are created
void tknDestroyShaderPtr(void *pTknGfx, void *pShader)
{
    TknGfx *pGfx = (TknGfx *)pTknGfx;
    TknShader *pTknShader = (TknShader *)pShader;
    vkDestroyShaderModule(pGfx->vkDevice, pTknShader->vkShaderModule, NULL);
    spvReflectDestroyShaderModule(&pTknShader->spvReflectShaderModule);
    tknFree(pTknShader);
}
