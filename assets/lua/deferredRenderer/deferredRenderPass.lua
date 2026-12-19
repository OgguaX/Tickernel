-- The deferred renderer, as Tickernel main's deferredRenderPass.lua: the geometry pass (voxel.wgsl) draws voxel
-- instances into the G-buffer (albedo, normal), then the lighting pass (lighting.wgsl) reads it pixel by pixel and
-- shades the swapchain.
local tkn = require("tkn")
local deferredRenderPass = {}

-- The geometry pass's inputs of voxel.wgsl, at @location 0, 1, ... in order: the mesh is the corners of a quad, each
-- instance a Voxel (tknVoxel.readTvoxInstances)
local quadVertexFields = {
    {name = "corner", type = tkn.TKN_TYPE_FLOAT32, count = 2},
}
local voxelInstanceFields = {
    {name = "position", type = tkn.TKN_TYPE_FLOAT32, count = 3},
    {name = "color", type = tkn.TKN_TYPE_UINT32, count = 1},
    {name = "normalMask", type = tkn.TKN_TYPE_UINT32, count = 1},
}

-- Its shaders are shaderPtrs, for the global bind group layout every pipeline shares; then createPipelines
function deferredRenderPass.setup(pTknGfx, assetsPath, pSwapchainAttachment)
    deferredRenderPass.pSwapchainAttachment = pSwapchainAttachment
    deferredRenderPass.pAlbedoAttachment = tkn.tknCreateAttachmentPtr(pTknGfx, tkn.TKN_TEXTURE_FORMAT_RGBA8_UNORM)
    deferredRenderPass.pNormalAttachment = tkn.tknCreateAttachmentPtr(pTknGfx, tkn.TKN_TEXTURE_FORMAT_RGBA16_FLOAT)
    deferredRenderPass.pDepthAttachment = tkn.tknCreateAttachmentPtr(pTknGfx, tkn.TKN_TEXTURE_FORMAT_DEPTH32_FLOAT)
    -- The render passes, begun every frame: the geometry into the attachments, then the lighting over the cleared swapchain
    deferredRenderPass.geometryRenderPass = {
        colorAttachments = {{
            pAttachment = deferredRenderPass.pAlbedoAttachment,
            loadOp = tkn.TKN_LOAD_OP_CLEAR,
            storeOp = tkn.TKN_STORE_OP_STORE,
            clearColor = {0, 0, 0, 0}, -- Alpha 0 marks the background for the lighting pass
        }, {
            pAttachment = deferredRenderPass.pNormalAttachment,
            loadOp = tkn.TKN_LOAD_OP_CLEAR,
            storeOp = tkn.TKN_STORE_OP_STORE,
            clearColor = {0, 0, 0, 0},
        }},
        pDepthStencilAttachment = deferredRenderPass.pDepthAttachment,
        depthLoadOp = tkn.TKN_LOAD_OP_CLEAR,
        depthStoreOp = tkn.TKN_STORE_OP_DISCARD,
        depthClearValue = 1,
    }
    deferredRenderPass.lightingRenderPass = {
        colorAttachments = {{
            pAttachment = pSwapchainAttachment,
            loadOp = tkn.TKN_LOAD_OP_CLEAR,
            storeOp = tkn.TKN_STORE_OP_STORE,
            clearColor = {0, 0, 0, 1},
        }},
    }

    deferredRenderPass.pQuadVertexFormat = tkn.tknCreateFormatPtr(pTknGfx, quadVertexFields)
    -- The format of the voxel instances drawn
    deferredRenderPass.pVoxelInstanceFormat = tkn.tknCreateFormatPtr(pTknGfx, voxelInstanceFields)
    -- A quad of two counter-clockwise triangles, a voxel wide
    deferredRenderPass.pQuadMesh = tkn.tknCreateMeshPtr(pTknGfx, deferredRenderPass.pQuadVertexFormat, {corner = {-0.5, -0.5, 0.5, -0.5, 0.5, 0.5, -0.5, 0.5}}, tkn.TKN_INDEX_FORMAT_UINT16, {0, 1, 2, 0, 2, 3})

    deferredRenderPass.pVoxelShader = tkn.tknCreateShaderPtrWithName(pTknGfx, assetsPath, "voxel")
    deferredRenderPass.pLightingShader = tkn.tknCreateShaderPtrWithName(pTknGfx, assetsPath, "lighting")
    deferredRenderPass.shaderPtrs = {deferredRenderPass.pVoxelShader, deferredRenderPass.pLightingShader}

    deferredRenderPass.pLightingPassBindGroupLayout = tkn.tknCreateBindGroupLayoutPtr(pTknGfx, {deferredRenderPass.pLightingShader}, tkn.PASS_GROUP)
    deferredRenderPass.pLightingPassBindGroup = tkn.tknCreateBindGroupPtr(pTknGfx, deferredRenderPass.pLightingPassBindGroupLayout, {{
        binding = 0,
        pResource = deferredRenderPass.pAlbedoAttachment,
    }, {
        binding = 1,
        pResource = deferredRenderPass.pNormalAttachment,
    }})
end

function deferredRenderPass.createPipelines(pTknGfx, pGlobalBindGroupLayout, pEmptyBindGroupLayout)
    deferredRenderPass.pVoxelPipeline = tkn.tknCreatePipelinePtr(pTknGfx, {
        pShader = deferredRenderPass.pVoxelShader,
        vertexEntryPoint = "vsVoxel",
        fragmentEntryPoint = "fsVoxel",
        pVertexFormat = deferredRenderPass.pQuadVertexFormat,
        pInstanceFormat = deferredRenderPass.pVoxelInstanceFormat,
        bindGroupLayoutPtrs = {pGlobalBindGroupLayout, pEmptyBindGroupLayout, pEmptyBindGroupLayout},
        colorTargets = {{pAttachment = deferredRenderPass.pAlbedoAttachment}, {pAttachment = deferredRenderPass.pNormalAttachment}},
        cullMode = tkn.TKN_CULL_MODE_NONE,
        pDepthStencilAttachment = deferredRenderPass.pDepthAttachment,
        depthWriteEnabled = true,
        depthCompareFunction = tkn.TKN_COMPARE_FUNCTION_LESS,
    })
    deferredRenderPass.pLightingPipeline = tkn.tknCreatePipelinePtr(pTknGfx, {
        pShader = deferredRenderPass.pLightingShader,
        vertexEntryPoint = "vsLighting",
        fragmentEntryPoint = "fsLighting",
        bindGroupLayoutPtrs = {pGlobalBindGroupLayout, deferredRenderPass.pLightingPassBindGroupLayout, pEmptyBindGroupLayout},
        colorTargets = {{pAttachment = deferredRenderPass.pSwapchainAttachment}},
        cullMode = tkn.TKN_CULL_MODE_NONE,
    })
end

-- The instances of voxelInstancePtrs are made with pVoxelInstanceFormat; the swapchain is cleared
function deferredRenderPass.record(pTknGfx, pGlobalBindGroup, pEmptyBindGroup, voxelInstancePtrs)
    tkn.tknBeginRenderPassPtr(pTknGfx, deferredRenderPass.geometryRenderPass)
    tkn.tknSetBindGroupPtr(pTknGfx, tkn.GLOBAL_GROUP, pGlobalBindGroup)
    tkn.tknSetBindGroupPtr(pTknGfx, tkn.PASS_GROUP, pEmptyBindGroup)
    tkn.tknSetBindGroupPtr(pTknGfx, tkn.PIPELINE_GROUP, pEmptyBindGroup)
    tkn.tknSetPipelinePtr(pTknGfx, deferredRenderPass.pVoxelPipeline)
    for _, pVoxelInstance in ipairs(voxelInstancePtrs) do
        tkn.tknDrawMeshPtr(pTknGfx, deferredRenderPass.pQuadMesh, pVoxelInstance)
    end
    tkn.tknEndRenderPassPtr(pTknGfx)

    tkn.tknBeginRenderPassPtr(pTknGfx, deferredRenderPass.lightingRenderPass)
    tkn.tknSetBindGroupPtr(pTknGfx, tkn.GLOBAL_GROUP, pGlobalBindGroup)
    tkn.tknSetBindGroupPtr(pTknGfx, tkn.PASS_GROUP, deferredRenderPass.pLightingPassBindGroup)
    tkn.tknSetBindGroupPtr(pTknGfx, tkn.PIPELINE_GROUP, pEmptyBindGroup)
    tkn.tknSetPipelinePtr(pTknGfx, deferredRenderPass.pLightingPipeline)
    tkn.tknDrawPtr(pTknGfx, 3) -- Fullscreen triangle
    tkn.tknEndRenderPassPtr(pTknGfx)
end

-- The instances made with pVoxelInstanceFormat are destroyed before
function deferredRenderPass.teardown(pTknGfx)
    tkn.tknDestroyPipelinePtr(pTknGfx, deferredRenderPass.pLightingPipeline)
    tkn.tknDestroyPipelinePtr(pTknGfx, deferredRenderPass.pVoxelPipeline)
    tkn.tknDestroyBindGroupPtr(pTknGfx, deferredRenderPass.pLightingPassBindGroup)
    tkn.tknDestroyBindGroupLayoutPtr(pTknGfx, deferredRenderPass.pLightingPassBindGroupLayout)
    tkn.tknDestroyShaderPtr(pTknGfx, deferredRenderPass.pLightingShader)
    tkn.tknDestroyShaderPtr(pTknGfx, deferredRenderPass.pVoxelShader)
    tkn.tknDestroyMeshPtr(pTknGfx, deferredRenderPass.pQuadMesh)
    tkn.tknDestroyFormatPtr(pTknGfx, deferredRenderPass.pVoxelInstanceFormat)
    tkn.tknDestroyFormatPtr(pTknGfx, deferredRenderPass.pQuadVertexFormat)
    tkn.tknDestroyAttachmentPtr(pTknGfx, deferredRenderPass.pDepthAttachment)
    tkn.tknDestroyAttachmentPtr(pTknGfx, deferredRenderPass.pNormalAttachment)
    tkn.tknDestroyAttachmentPtr(pTknGfx, deferredRenderPass.pAlbedoAttachment)
end

return deferredRenderPass
