-- Entry script, driven by lua/src/tknLua.c: start / update / stop. As Tickernel main's tknEngine.lua it owns what every
-- pass shares (the global uniform buffer, the empty bind group) and the scene: the voxel model mushroom.tvox, the camera
-- circling it, drawn by deferredRenderPass, then uiRenderPass over it.
local tkn = require("tkn")
local tknMath = require("tknMath")
local tknVoxel = require("tknVoxel")
local deferredRenderPass = require("deferredRenderer.deferredRenderPass")
local uiRenderPass = require("ui.uiRenderPass")

local main = {}

-- The fields of the formats (tknCreateFormatPtr), as Tickernel main's: Lua decides the layout, fields packed in order,
-- and the shaders declare it. The Global of global.wgsl
local globalFields = {
    {name = "view", type = tkn.TKN_TYPE_FLOAT32, count = 16},
    {name = "projection", type = tkn.TKN_TYPE_FLOAT32, count = 16},
    {name = "time", type = tkn.TKN_TYPE_FLOAT32, count = 1},
}

function main.start(pTknGfx, assetsPath)
    local pSwapchainAttachment = tkn.tknGetSwapchainAttachmentPtr(pTknGfx)
    main.pEmptyBindGroupLayout = tkn.tknCreateBindGroupLayoutPtr(pTknGfx, {}, 0)
    main.pEmptyBindGroup = tkn.tknCreateBindGroupPtr(pTknGfx, main.pEmptyBindGroupLayout, {})
    main.pGlobalFormat = tkn.tknCreateFormatPtr(pTknGfx, globalFields)
    main.pGlobalUniformBuffer = tkn.tknCreateUniformBufferPtr(pTknGfx, main.pGlobalFormat)

    deferredRenderPass.setup(pTknGfx, assetsPath, pSwapchainAttachment)
    uiRenderPass.setup(pTknGfx, assetsPath, pSwapchainAttachment)
    -- Bind group layouts are reflected from the shaders: the global one from those of every pass, as every pipeline shares it
    local shaderPtrs = {}
    for _, pass in ipairs({deferredRenderPass, uiRenderPass}) do
        table.move(pass.shaderPtrs, 1, #pass.shaderPtrs, #shaderPtrs + 1, shaderPtrs)
    end
    main.pGlobalBindGroupLayout = tkn.tknCreateBindGroupLayoutPtr(pTknGfx, shaderPtrs, tkn.GLOBAL_GROUP)
    main.pGlobalBindGroup = tkn.tknCreateBindGroupPtr(pTknGfx, main.pGlobalBindGroupLayout, {{
        binding = 0,
        pResource = main.pGlobalUniformBuffer,
    }})
    deferredRenderPass.createPipelines(pTknGfx, main.pGlobalBindGroupLayout, main.pEmptyBindGroupLayout)
    uiRenderPass.createPipelines(pTknGfx, main.pGlobalBindGroupLayout, main.pEmptyBindGroupLayout)

    main.pVoxelInstance = tkn.tknCreateInstancePtr(pTknGfx, deferredRenderPass.pVoxelInstanceFormat, tknVoxel.readTvoxInstances(assetsPath .. "/models/mushroom.tvox"))
end

function main.update(pTknGfx, time, width, height)
    local angle = time * 0.5
    tkn.tknUpdateUniformBufferPtr(pTknGfx, main.pGlobalUniformBuffer, {
        view = tknMath.lookAtOrigin({30 * math.cos(angle), 30 * math.sin(angle), 15}),
        projection = tknMath.perspective(math.rad(45), width / height, 1, 200),
        time = time,
    })
    deferredRenderPass.record(pTknGfx, main.pGlobalBindGroup, main.pEmptyBindGroup, {main.pVoxelInstance})
    uiRenderPass.record(pTknGfx, main.pGlobalBindGroup, main.pEmptyBindGroup)
end

function main.stop(pTknGfx)
    tkn.tknDestroyInstancePtr(pTknGfx, main.pVoxelInstance)
    uiRenderPass.teardown(pTknGfx)
    deferredRenderPass.teardown(pTknGfx)
    tkn.tknDestroyBindGroupPtr(pTknGfx, main.pGlobalBindGroup)
    tkn.tknDestroyBindGroupLayoutPtr(pTknGfx, main.pGlobalBindGroupLayout)
    tkn.tknDestroyUniformBufferPtr(pTknGfx, main.pGlobalUniformBuffer)
    tkn.tknDestroyFormatPtr(pTknGfx, main.pGlobalFormat)
    tkn.tknDestroyBindGroupPtr(pTknGfx, main.pEmptyBindGroup)
    tkn.tknDestroyBindGroupLayoutPtr(pTknGfx, main.pEmptyBindGroupLayout)
end

return main
