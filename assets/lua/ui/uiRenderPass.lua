-- The UI's render pass, as Tickernel main's uiRenderPass.lua with its imagePipeline.lua and textPipeline.lua: the nodes
-- (ui.lua) over the frame, masked by a stencil attachment whose value is how many masks a fragment is inside.
local tkn = require("tkn")
local uiRenderPass = {}

-- Its shader is in shaderPtrs, for the global bind group layout every pipeline shares; then createPipelines
function uiRenderPass.setup(pTknGfx, assetsPath, pSwapchainAttachment)
    uiRenderPass.pSwapchainAttachment = pSwapchainAttachment
    uiRenderPass.pStencilAttachment = tkn.tknCreateAttachmentPtr(pTknGfx, tkn.TKN_TEXTURE_FORMAT_STENCIL8)
    -- Over the swapchain as the passes before left it, with no mask yet
    uiRenderPass.renderPass = {
        colorAttachments = {{
            pAttachment = pSwapchainAttachment,
            loadOp = tkn.TKN_LOAD_OP_LOAD,
            storeOp = tkn.TKN_STORE_OP_STORE,
        }},
        pDepthStencilAttachment = uiRenderPass.pStencilAttachment,
        stencilLoadOp = tkn.TKN_LOAD_OP_CLEAR,
        stencilStoreOp = tkn.TKN_STORE_OP_DISCARD,
        stencilClearValue = 0,
    }
    uiRenderPass.pShader = tkn.tknCreateShaderPtrWithName(pTknGfx, assetsPath, "ui")
    uiRenderPass.shaderPtrs = {uiRenderPass.pShader}
    -- An image's or a font's texture and the sampler (ui.wgsl), set per node
    uiRenderPass.pBindGroupLayout = tkn.tknCreateBindGroupLayoutPtr(pTknGfx, {uiRenderPass.pShader}, tkn.PIPELINE_GROUP)
    -- Tickernel main's sampler clamps to a transparent border, which WebGPU has not: images are cut at whole texels
    uiRenderPass.pSampler = tkn.tknCreateSamplerPtr(pTknGfx, tkn.TKN_FILTER_LINEAR, tkn.TKN_FILTER_LINEAR, tkn.TKN_ADDRESS_MODE_CLAMP_TO_EDGE, tkn.TKN_ADDRESS_MODE_CLAMP_TO_EDGE)
end

-- The bind group of a texture, for the nodes that draw it
function uiRenderPass.createBindGroupPtr(pTknGfx, pTexture)
    return tkn.tknCreateBindGroupPtr(pTknGfx, uiRenderPass.pBindGroupLayout, {{
        binding = 0,
        pResource = pTexture,
    }, {
        binding = 1,
        pResource = uiRenderPass.pSampler,
    }})
end

-- A fragment is drawn where the stencil equals the reference, the number of masks around the node (ui.lua); a mask adds
-- itself where it draws, and takes itself back after its children
local function createPipelinePtr(pTknGfx, pGlobalBindGroupLayout, pEmptyBindGroupLayout, pVertexFormat, pInstanceFormat, fragmentEntryPoint, stencilPassOperation)
    return tkn.tknCreatePipelinePtr(pTknGfx, {
        pShader = uiRenderPass.pShader,
        vertexEntryPoint = "vsUi",
        fragmentEntryPoint = fragmentEntryPoint,
        pVertexFormat = pVertexFormat,
        pInstanceFormat = pInstanceFormat,
        bindGroupLayoutPtrs = {pGlobalBindGroupLayout, pEmptyBindGroupLayout, uiRenderPass.pBindGroupLayout},
        -- Tickernel main's UI blending: color over the frame by its alpha, the frame's alpha replaced
        colorTargets = {{
            pAttachment = uiRenderPass.pSwapchainAttachment,
            blend = {
                color = {operation = tkn.TKN_BLEND_OPERATION_ADD, srcFactor = tkn.TKN_BLEND_FACTOR_SRC_ALPHA, dstFactor = tkn.TKN_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA},
                alpha = {operation = tkn.TKN_BLEND_OPERATION_ADD, srcFactor = tkn.TKN_BLEND_FACTOR_ONE, dstFactor = tkn.TKN_BLEND_FACTOR_ZERO},
            },
        }},
        cullMode = tkn.TKN_CULL_MODE_NONE,
        pDepthStencilAttachment = uiRenderPass.pStencilAttachment,
        stencilCompareFunction = tkn.TKN_COMPARE_FUNCTION_EQUAL,
        stencilPassOperation = stencilPassOperation,
    })
end

function uiRenderPass.createPipelines(pTknGfx, pGlobalBindGroupLayout, pEmptyBindGroupLayout, pVertexFormat, pInstanceFormat)
    local function create(fragmentEntryPoint, stencilPassOperation)
        return createPipelinePtr(pTknGfx, pGlobalBindGroupLayout, pEmptyBindGroupLayout, pVertexFormat, pInstanceFormat, fragmentEntryPoint, stencilPassOperation)
    end
    uiRenderPass.pImagePipeline = create("fsImage", tkn.TKN_STENCIL_OPERATION_KEEP)
    uiRenderPass.pMaskPipeline = create("fsImage", tkn.TKN_STENCIL_OPERATION_INCREMENT_CLAMP)
    uiRenderPass.pClearMaskPipeline = create("fsImage", tkn.TKN_STENCIL_OPERATION_DECREMENT_CLAMP)
    uiRenderPass.pTextPipeline = create("fsText", tkn.TKN_STENCIL_OPERATION_KEEP)
end

function uiRenderPass.begin(pTknGfx, pGlobalBindGroup, pEmptyBindGroup)
    tkn.tknBeginRenderPassPtr(pTknGfx, uiRenderPass.renderPass)
    tkn.tknSetBindGroupPtr(pTknGfx, tkn.GLOBAL_GROUP, pGlobalBindGroup)
    tkn.tknSetBindGroupPtr(pTknGfx, tkn.PASS_GROUP, pEmptyBindGroup)
end

function uiRenderPass.teardown(pTknGfx)
    tkn.tknDestroyPipelinePtr(pTknGfx, uiRenderPass.pTextPipeline)
    tkn.tknDestroyPipelinePtr(pTknGfx, uiRenderPass.pClearMaskPipeline)
    tkn.tknDestroyPipelinePtr(pTknGfx, uiRenderPass.pMaskPipeline)
    tkn.tknDestroyPipelinePtr(pTknGfx, uiRenderPass.pImagePipeline)
    tkn.tknDestroySamplerPtr(pTknGfx, uiRenderPass.pSampler)
    tkn.tknDestroyBindGroupLayoutPtr(pTknGfx, uiRenderPass.pBindGroupLayout)
    tkn.tknDestroyShaderPtr(pTknGfx, uiRenderPass.pShader)
    tkn.tknDestroyAttachmentPtr(pTknGfx, uiRenderPass.pStencilAttachment)
end

return uiRenderPass
