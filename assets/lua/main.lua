-- Entry script, driven by lua/src/tknLua.c: start / update / stop. As Tickernel main's tknEngine.lua it owns what every
-- pass shares (the global uniform buffer, the empty bind group) and the scene: the voxel model mushroom.tvox, the camera
-- circling it, drawn by deferredRenderPass, then the UI over it: a root for the game's and one for the editor's panels.
local tkn = require("tkn")
local tknMath = require("tknMath")
local tknVoxel = require("tknVoxel")
local deferredRenderPass = require("deferredRenderer.deferredRenderPass")
local ui = require("ui.ui")
local tknWidgetConfig = require("engine.widgets.tknWidgetConfig")
local tknScrollViewWidget = require("engine.widgets.tknScrollViewWidget")
local tknInputFieldWidget = require("engine.widgets.tknInputFieldWidget")
local editorPanel = require("engine.panels.editorPanel")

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
    ui.setup(pTknGfx, assetsPath, pSwapchainAttachment)
    -- Bind group layouts are reflected from the shaders: the global one from those of every pass, as every pipeline shares it
    local shaderPtrs = {}
    for _, pass in ipairs({deferredRenderPass, ui}) do
        table.move(pass.shaderPtrs, 1, #pass.shaderPtrs, #shaderPtrs + 1, shaderPtrs)
    end
    main.pGlobalBindGroupLayout = tkn.tknCreateBindGroupLayoutPtr(pTknGfx, shaderPtrs, tkn.GLOBAL_GROUP)
    main.pGlobalBindGroup = tkn.tknCreateBindGroupPtr(pTknGfx, main.pGlobalBindGroupLayout, {{
        binding = 0,
        pResource = main.pGlobalUniformBuffer,
    }})
    deferredRenderPass.createPipelines(pTknGfx, main.pGlobalBindGroupLayout, main.pEmptyBindGroupLayout)
    ui.createPipelines(pTknGfx, main.pGlobalBindGroupLayout, main.pEmptyBindGroupLayout)

    main.pVoxelInstance = tkn.tknCreateInstancePtr(pTknGfx, deferredRenderPass.pVoxelInstanceFormat, tknVoxel.readTvoxInstances(assetsPath .. "/models/mushroom.tvox"))
    main.voxelInstancePtrs = {main.pVoxelInstance}
    -- Written every frame: the tables are made once
    main.globalUniform = {view = {}, projection = {}, time = 0}

    tknWidgetConfig.setup(pTknGfx)
    main.gameRootNode = ui.addNode(pTknGfx, ui.rootNode, 1, "TickernelEngine", tknWidgetConfig.fullRelativeOrientation, tknWidgetConfig.fullRelativeOrientation, tknWidgetConfig.defaultTransform)
    main.editorRootNode = ui.addNode(pTknGfx, ui.rootNode, 2, "Editor", tknWidgetConfig.fullRelativeOrientation, tknWidgetConfig.fullRelativeOrientation, tknWidgetConfig.defaultTransform)
    main.editorPanel = editorPanel.create(pTknGfx, main.editorRootNode)
    main.frameCount = 0
end

function main.update(pTknGfx, time, width, height)
    local angle = time * 0.5
    local globalUniform = main.globalUniform
    tknMath.lookAtOrigin(30 * math.cos(angle), 30 * math.sin(angle), 15, globalUniform.view)
    tknMath.perspective(math.rad(45), width / height, 1, 200, globalUniform.projection)
    globalUniform.time = time
    tkn.tknUpdateUniformBufferPtr(pTknGfx, main.pGlobalUniformBuffer, globalUniform)
    main.frameCount = main.frameCount + 1
    -- Before ui.update, which lays out the text it typed this frame
    tknInputFieldWidget.update(main.frameCount)
    ui.update(pTknGfx, width, height)
    tknScrollViewWidget.update()
    deferredRenderPass.record(pTknGfx, main.pGlobalBindGroup, main.pEmptyBindGroup, main.voxelInstancePtrs)
    ui.record(pTknGfx, main.pGlobalBindGroup, main.pEmptyBindGroup)
end

function main.stop(pTknGfx)
    editorPanel.destroy(pTknGfx, main.editorPanel)
    ui.removeNode(pTknGfx, main.editorRootNode)
    ui.removeNode(pTknGfx, main.gameRootNode)
    tknWidgetConfig.teardown(pTknGfx)
    tkn.tknDestroyInstancePtr(pTknGfx, main.pVoxelInstance)
    ui.teardown(pTknGfx)
    deferredRenderPass.teardown(pTknGfx)
    tkn.tknDestroyBindGroupPtr(pTknGfx, main.pGlobalBindGroup)
    tkn.tknDestroyBindGroupLayoutPtr(pTknGfx, main.pGlobalBindGroupLayout)
    tkn.tknDestroyUniformBufferPtr(pTknGfx, main.pGlobalUniformBuffer)
    tkn.tknDestroyFormatPtr(pTknGfx, main.pGlobalFormat)
    tkn.tknDestroyBindGroupPtr(pTknGfx, main.pEmptyBindGroup)
    tkn.tknDestroyBindGroupLayoutPtr(pTknGfx, main.pEmptyBindGroupLayout)
end

return main
