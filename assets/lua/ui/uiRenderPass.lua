-- The UI over the frame, as Tickernel main's uiRenderPass.lua: for now one textured overlay (overlay.wgsl), a color
-- gradient masked to a disc, blended as main's UI blends.
local tkn = require("tkn")
local uiRenderPass = {}

-- The overlay's textures, size x size: a color gradient of alpha 0.75, and a mask of a disc
local function createOverlayTextures(pTknGfx, size)
    local colors = {}
    local mask = {}
    for y = 0, size - 1 do
        for x = 0, size - 1 do
            colors[#colors + 1] = string.pack("BBBB", x * 255 // (size - 1), y * 255 // (size - 1), 255 - x * 255 // (size - 1), 192)
            local dx = x - (size - 1) / 2
            local dy = y - (size - 1) / 2
            mask[#mask + 1] = string.char(dx * dx + dy * dy < (size / 2 - 2) ^ 2 and 255 or 0)
        end
    end
    local pColorTexture = tkn.tknCreateTexturePtr(pTknGfx, tkn.TKN_TEXTURE_FORMAT_RGBA8_UNORM, size, size)
    tkn.tknUpdateTexturePtr(pTknGfx, pColorTexture, 0, 0, size, size, table.concat(colors))
    local pMaskTexture = tkn.tknCreateTexturePtr(pTknGfx, tkn.TKN_TEXTURE_FORMAT_R8_UNORM, size, size)
    tkn.tknUpdateTexturePtr(pTknGfx, pMaskTexture, 0, 0, size, size, table.concat(mask))
    return pColorTexture, pMaskTexture
end

-- Its shaders are shaderPtrs, for the global bind group layout every pipeline shares; then createPipelines
function uiRenderPass.setup(pTknGfx, assetsPath, pSwapchainAttachment)
    uiRenderPass.pSwapchainAttachment = pSwapchainAttachment
    uiRenderPass.pOverlayShader = tkn.tknCreateShaderPtrWithName(pTknGfx, assetsPath, "overlay")
    uiRenderPass.shaderPtrs = {uiRenderPass.pOverlayShader}
    uiRenderPass.pOverlayColorTexture, uiRenderPass.pOverlayMaskTexture = createOverlayTextures(pTknGfx, 64)
    uiRenderPass.pOverlaySampler = tkn.tknCreateSamplerPtr(pTknGfx, tkn.TKN_FILTER_LINEAR, tkn.TKN_FILTER_LINEAR, tkn.TKN_ADDRESS_MODE_CLAMP_TO_EDGE, tkn.TKN_ADDRESS_MODE_CLAMP_TO_EDGE)
    uiRenderPass.pOverlayBindGroupLayout = tkn.tknCreateBindGroupLayoutPtr(pTknGfx, {uiRenderPass.pOverlayShader}, tkn.PIPELINE_GROUP)
    uiRenderPass.pOverlayBindGroup = tkn.tknCreateBindGroupPtr(pTknGfx, uiRenderPass.pOverlayBindGroupLayout, {{
        binding = 0,
        pResource = uiRenderPass.pOverlayColorTexture,
    }, {
        binding = 1,
        pResource = uiRenderPass.pOverlayMaskTexture,
    }, {
        binding = 2,
        pResource = uiRenderPass.pOverlaySampler,
    }})
end

function uiRenderPass.createPipelines(pTknGfx, pGlobalBindGroupLayout, pEmptyBindGroupLayout)
    uiRenderPass.pOverlayPipeline = tkn.tknCreatePipelinePtr(pTknGfx, {
        pShader = uiRenderPass.pOverlayShader,
        vertexEntryPoint = "vsOverlay",
        fragmentEntryPoint = "fsOverlay",
        bindGroupLayoutPtrs = {pGlobalBindGroupLayout, pEmptyBindGroupLayout, uiRenderPass.pOverlayBindGroupLayout},
        -- Tickernel main's UI blending: color over the frame by its alpha, the frame's alpha replaced
        colorTargets = {{
            pAttachment = uiRenderPass.pSwapchainAttachment,
            blend = {
                color = {operation = tkn.TKN_BLEND_OPERATION_ADD, srcFactor = tkn.TKN_BLEND_FACTOR_SRC_ALPHA, dstFactor = tkn.TKN_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA},
                alpha = {operation = tkn.TKN_BLEND_OPERATION_ADD, srcFactor = tkn.TKN_BLEND_FACTOR_ONE, dstFactor = tkn.TKN_BLEND_FACTOR_ZERO},
            },
        }},
        cullMode = tkn.TKN_CULL_MODE_NONE,
    })
end

-- Over the swapchain as the passes before left it
function uiRenderPass.record(pTknGfx, pGlobalBindGroup, pEmptyBindGroup)
    tkn.tknBeginRenderPassPtr(pTknGfx, {
        colorAttachments = {{
            pAttachment = uiRenderPass.pSwapchainAttachment,
            loadOp = tkn.TKN_LOAD_OP_LOAD,
            storeOp = tkn.TKN_STORE_OP_STORE,
        }},
    })
    tkn.tknSetBindGroupPtr(pTknGfx, tkn.GLOBAL_GROUP, pGlobalBindGroup)
    tkn.tknSetBindGroupPtr(pTknGfx, tkn.PASS_GROUP, pEmptyBindGroup)
    tkn.tknSetBindGroupPtr(pTknGfx, tkn.PIPELINE_GROUP, uiRenderPass.pOverlayBindGroup)
    tkn.tknSetPipelinePtr(pTknGfx, uiRenderPass.pOverlayPipeline)
    tkn.tknDrawPtr(pTknGfx, 6)
    tkn.tknEndRenderPassPtr(pTknGfx)
end

function uiRenderPass.teardown(pTknGfx)
    tkn.tknDestroyPipelinePtr(pTknGfx, uiRenderPass.pOverlayPipeline)
    tkn.tknDestroyBindGroupPtr(pTknGfx, uiRenderPass.pOverlayBindGroup)
    tkn.tknDestroyBindGroupLayoutPtr(pTknGfx, uiRenderPass.pOverlayBindGroupLayout)
    tkn.tknDestroySamplerPtr(pTknGfx, uiRenderPass.pOverlaySampler)
    tkn.tknDestroyTexturePtr(pTknGfx, uiRenderPass.pOverlayMaskTexture)
    tkn.tknDestroyTexturePtr(pTknGfx, uiRenderPass.pOverlayColorTexture)
    tkn.tknDestroyShaderPtr(pTknGfx, uiRenderPass.pOverlayShader)
end

return uiRenderPass
