-- The UI, as Tickernel main's ui.lua: a tree of nodes laid out in their parents' rects, in NDC with y down. A length or
-- an offset that is an integer is pixels, a float NDC. Every node that draws is a mesh of its own and an instance.
--
-- Input, unlike main's: the pointer and the keyboard focus are kept apart. The node pressed on captures the pointer, its
-- processInput called from that press until it returns false; a press focuses the node pressed on if it is focusable (an
-- onFocusChange), else nothing. Main let one node hold both, so a focused input field kept every press, lost its focus
-- when the pointer left it, and nodes were picked again every frame the button was held.
local ui = {}
local tknMath = require("tknMath")
local tkn = require("tkn")
local imageNode = require("ui.imageNode")
local textNode = require("ui.textNode")
local interactableNode = require("ui.interactableNode")
local uiRenderPass = require("ui.uiRenderPass")
local input = require("input")
local colorPreset = require("ui.colorPreset")

-- The vertex and instance fields of ui.wgsl's vsUi. The 3 x 3 model is 3 columns: a vertex input holds 4 values at most.
ui.vertexFields = {
    {name = "position", type = tkn.TKN_TYPE_FLOAT32, count = 2},
    {name = "uv", type = tkn.TKN_TYPE_FLOAT32, count = 2},
}
ui.instanceFields = {
    {name = "model0", type = tkn.TKN_TYPE_FLOAT32, count = 3},
    {name = "model1", type = tkn.TKN_TYPE_FLOAT32, count = 3},
    {name = "model2", type = tkn.TKN_TYPE_FLOAT32, count = 3},
    {name = "color", type = tkn.TKN_TYPE_UINT32, count = 1},
    {name = "alphaThreshold", type = tkn.TKN_TYPE_FLOAT32, count = 1},
}

-- The values of an instance, filled again for each write: tknUpdateInstancePtr reads them before it returns
local instanceValues = {model0 = {}, model1 = {}, model2 = {}}

-- Writes the one instance of a node: model is 9 values, column by column, color 0xRRGGBBAA
local function writeInstance(pTknGfx, pInstance, model, color, alphaThreshold)
    for index = 1, 3 do
        instanceValues.model0[index] = model[index]
        instanceValues.model1[index] = model[index + 3]
        instanceValues.model2[index] = model[index + 6]
    end
    instanceValues.color = tknMath.rgbaToAbgr(color)
    instanceValues.alphaThreshold = alphaThreshold
    tkn.tknUpdateInstancePtr(pTknGfx, pInstance, 1, 0, instanceValues)
end

local function calculateOrientation(node, key, screenLength)
    local orientation = node[key]
    local parentLengthNdc = node.parent and (node.parent.rect[key].max - node.parent.rect[key].min) or 2
    local lengthNdc, offsetToParentNdc
    local parentPivot = node.parent and node.parent[key].pivot or 0.5
    if orientation.type == ui.layoutType.anchored then
        if math.type(orientation.length) == "integer" then
            lengthNdc = orientation.length / screenLength * 2
        else
            lengthNdc = orientation.length
        end
        offsetToParentNdc = (orientation.anchor - parentPivot) * parentLengthNdc
    elseif orientation.type == ui.layoutType.relative then
        local minOffsetToParentNdc, maxOffsetToParentNdc
        if math.type(orientation.minOffset) == "integer" then
            minOffsetToParentNdc = orientation.minOffset / screenLength * 2
        else
            minOffsetToParentNdc = orientation.minOffset
        end
        if math.type(orientation.maxOffset) == "integer" then
            maxOffsetToParentNdc = orientation.maxOffset / screenLength * 2
        else
            maxOffsetToParentNdc = orientation.maxOffset
        end
        lengthNdc = parentLengthNdc - minOffsetToParentNdc + maxOffsetToParentNdc
        lengthNdc = lengthNdc < 0 and 0 or lengthNdc
        local anchorToParent = (minOffsetToParentNdc + lengthNdc * orientation.pivot) / parentLengthNdc
        offsetToParentNdc = (anchorToParent - parentPivot) * parentLengthNdc
    else
        error("Unknown orientation type " .. tostring(orientation.type))
    end

    if math.type(orientation.offset) == "integer" then
        offsetToParentNdc = offsetToParentNdc + orientation.offset / screenLength * 2
    else
        offsetToParentNdc = offsetToParentNdc + orientation.offset
    end

    local rectMin = -lengthNdc * orientation.pivot
    local rectMax = lengthNdc * (1 - orientation.pivot)
    orientation.dirty = false
    return rectMin, rectMax, offsetToParentNdc
end

-- The parent's flags say what changed in it: its bounds (horizontal, vertical), its model, color or active. A child's
-- layout only follows its parent's bounds; the parent's offset reaches it through the model.
local function updateNodeRecursively(pTknGfx, node, screenWidth, screenHeight, screenWidthDirty, screenHeightDirty, parentHorizontalDirty, parentVerticalDirty, parentModelDirty, parentColorDirty, parentActiveDirty)
    if node.rect == nil then
        node.rect = {
            horizontal = {},
            vertical = {},
            model = {},
            color = nil,
            active = false,
        }
    end
    local rect = node.rect

    local modelDirty = false
    local horizontalDirty = false
    local verticalDirty = false
    if node.horizontal.dirty or screenWidthDirty or parentHorizontalDirty then
        local rectHorizontalMin, rectHorizontalMax, offsetToParentX = calculateOrientation(node, ui.orientationType.horizontal, screenWidth)
        if rect.horizontal.min ~= rectHorizontalMin or rect.horizontal.max ~= rectHorizontalMax then
            rect.horizontal.min = rectHorizontalMin
            rect.horizontal.max = rectHorizontalMax
            horizontalDirty = true
        end
        if rect.horizontal.offset ~= offsetToParentX then
            rect.horizontal.offset = offsetToParentX
            modelDirty = true
        end
        node.horizontal.dirty = false
    end

    if node.vertical.dirty or screenHeightDirty or parentVerticalDirty then
        local rectVerticalMin, rectVerticalMax, offsetToParentY = calculateOrientation(node, ui.orientationType.vertical, screenHeight)
        if rect.vertical.min ~= rectVerticalMin or rect.vertical.max ~= rectVerticalMax then
            rect.vertical.min = rectVerticalMin
            rect.vertical.max = rectVerticalMax
            verticalDirty = true
        end
        if rect.vertical.offset ~= offsetToParentY then
            rect.vertical.offset = offsetToParentY
            modelDirty = true
        end
        node.vertical.dirty = false
    end

    local instanceDirty = false
    local modelChanged = false
    if parentModelDirty or modelDirty or node.transform.modelDirty then
        local scaleX = node.transform.horizontalScale
        local scaleY = node.transform.verticalScale
        local cosR = math.cos(node.transform.rotation)
        local sinR = math.sin(node.transform.rotation)
        -- Column by column: the rotated and scaled axes, then the offset to the parent
        local localModel = {scaleX * cosR, scaleX * sinR, 0, -scaleY * sinR, scaleY * cosR, 0, rect.horizontal.offset, rect.vertical.offset, 1}
        local model = node.parent and tknMath.multiplyMatrix3x3(node.parent.rect.model, localModel) or localModel
        for index = 1, 9 do
            if rect.model[index] ~= model[index] then
                modelChanged = true
                rect.model[index] = model[index]
            end
        end
        node.transform.modelDirty = false
    end
    instanceDirty = modelChanged

    local colorChanged = false
    if node.transform.colorDirty or parentColorDirty or rect.color == nil then
        local parentRectColor = node.parent and node.parent.rect.color or colorPreset.white
        local rectColor = tknMath.multiplyColors(parentRectColor, node.transform.color or colorPreset.white)
        if rect.color ~= rectColor then
            colorChanged = true
            rect.color = rectColor
        end
        node.transform.colorDirty = false
    end
    instanceDirty = instanceDirty or colorChanged or node.colorDirty
    node.colorDirty = nil

    local screenSizeDirty = screenWidthDirty or screenHeightDirty
    local boundsDirty = horizontalDirty or verticalDirty
    if node.type == ui.nodeType.imageNode then
        imageNode.updateMeshPtr(pTknGfx, node, screenWidth, screenHeight, boundsDirty, screenSizeDirty)
    elseif node.type == ui.nodeType.textNode then
        textNode.updateMeshPtr(pTknGfx, node, screenWidth, screenHeight, boundsDirty, screenSizeDirty)
    end

    if instanceDirty then
        local color = node.color and tknMath.multiplyColors(rect.color, node.color)
        if node.type == ui.nodeType.imageNode then
            imageNode.updateInstancePtr(pTknGfx, node, writeInstance, rect.model, color)
        elseif node.type == ui.nodeType.textNode then
            writeInstance(pTknGfx, node.pInstance, rect.model, color, node.alphaThreshold)
        end
    end

    local activeChanged = false
    if node.transform.activeDirty or parentActiveDirty then
        local active = (node.parent == nil or node.parent.rect.active) and node.transform.active
        activeChanged = rect.active ~= active
        rect.active = active
        node.transform.activeDirty = false
    end

    for _, child in ipairs(node.children) do
        updateNodeRecursively(pTknGfx, child, screenWidth, screenHeight, screenWidthDirty, screenHeightDirty, horizontalDirty, verticalDirty, modelChanged, colorChanged, activeChanged)
    end
end

-- The topmost active interactable node at the point: the last drawn
local function getInteractableNodeAt(node, xNdc, yNdc)
    if not node.rect or not node.rect.active then
        return nil
    end
    for index = #node.children, 1, -1 do
        local foundNode = getInteractableNodeAt(node.children[index], xNdc, yNdc)
        if foundNode then
            return foundNode
        end
    end
    if node.type == ui.nodeType.interactableNode and node.processInput and ui.rectContainsPoint(node.rect, xNdc, yNdc) then
        return node
    end
    return nil
end

local function isInSubtree(node, root)
    while node do
        if node == root then
            return true
        end
        node = node.parent
    end
    return false
end

local function removeNodeRecursively(pTknGfx, node)
    for index = #node.children, 1, -1 do
        removeNodeRecursively(pTknGfx, node.children[index])
    end

    if node.type == ui.nodeType.imageNode then
        imageNode.teardownNode(pTknGfx, node)
    elseif node.type == ui.nodeType.textNode then
        textNode.teardownNode(pTknGfx, node)
    elseif node.type == ui.nodeType.interactableNode then
        interactableNode.teardownNode(node)
    elseif node.type == ui.nodeType.node then
        node.type = nil
    else
        error("ui.removeNode: unsupported component type " .. tostring(node.type))
    end

    node.name = nil
    node.parent = nil
    node.children = {}
    node.rect = nil
end

function ui.setNodeOrientation(node, orientationKey, orientation)
    local nodeOrientation = node[orientationKey]
    if orientation.type == ui.layoutType.anchored then
        nodeOrientation.type = ui.layoutType.anchored
        nodeOrientation.anchor = orientation.anchor
        nodeOrientation.pivot = orientation.pivot
        nodeOrientation.length = orientation.length
        nodeOrientation.offset = orientation.offset
    elseif orientation.type == ui.layoutType.relative then
        nodeOrientation.type = ui.layoutType.relative
        nodeOrientation.pivot = orientation.pivot
        nodeOrientation.minOffset = orientation.minOffset
        nodeOrientation.maxOffset = orientation.maxOffset
        nodeOrientation.offset = orientation.offset
    else
        error("ui.setNodeOrientation: unknown layout type " .. tostring(orientation.type))
    end
    nodeOrientation.dirty = true
end

function ui.setNodeTransformRotation(node, rotation)
    node.transform.modelDirty = node.transform.modelDirty or node.transform.rotation ~= rotation
    node.transform.rotation = rotation
end

function ui.setNodeTransformScale(node, horizontalScale, verticalScale)
    node.transform.modelDirty = node.transform.modelDirty or node.transform.horizontalScale ~= horizontalScale or node.transform.verticalScale ~= verticalScale
    node.transform.horizontalScale = horizontalScale
    node.transform.verticalScale = verticalScale
end

function ui.setNodeTransformColor(node, color)
    node.transform.colorDirty = node.transform.colorDirty or node.transform.color ~= color
    node.transform.color = color
end

function ui.setNodeTransformActive(node, active)
    node.transform.activeDirty = node.transform.activeDirty or node.transform.active ~= active
    node.transform.active = active
end

local function addNodeInternal(parent, index, name, horizontal, vertical, transform)
    local node = {
        name = name,
        children = {},
        parent = parent,
        horizontal = {},
        vertical = {},
        transform = {},
    }
    ui.setNodeOrientation(node, ui.orientationType.horizontal, horizontal)
    ui.setNodeOrientation(node, ui.orientationType.vertical, vertical)
    ui.setNodeTransformRotation(node, transform.rotation)
    ui.setNodeTransformScale(node, transform.horizontalScale, transform.verticalScale)
    ui.setNodeTransformColor(node, transform.color)
    ui.setNodeTransformActive(node, transform.active)

    if parent == nil then
        assert(ui.rootNode == nil, "ui.addNode: rootNode is not nil")
        ui.rootNode = node
    else
        if index then
            assert(index >= 1 and index <= #parent.children + 1, "ui.addNode: index out of bounds")
            table.insert(parent.children, index, node)
        else
            table.insert(parent.children, node)
        end
    end
    return node
end

-- Its shader is in shaderPtrs (uiRenderPass); then createPipelines
function ui.setup(pTknGfx, assetsPath, pSwapchainAttachment)
    ui.layoutType = {
        anchored = "anchored",
        relative = "relative",
    }
    ui.orientationType = {
        horizontal = "horizontal",
        vertical = "vertical",
    }
    ui.nodeType = {
        node = "node",
        imageNode = "imageNode",
        textNode = "textNode",
        interactableNode = "interactableNode",
    }
    ui.pVertexFormat = tkn.tknCreateFormatPtr(pTknGfx, ui.vertexFields)
    ui.pInstanceFormat = tkn.tknCreateFormatPtr(pTknGfx, ui.instanceFields)
    uiRenderPass.setup(pTknGfx, assetsPath, pSwapchainAttachment)
    ui.shaderPtrs = uiRenderPass.shaderPtrs

    imageNode.setup(assetsPath)
    ui.fitModeType = imageNode.fitModeType
    textNode.setup(pTknGfx, assetsPath)
    ui.previousMouseState = input.inputState.idle

    local fullOrientation = {
        type = ui.layoutType.relative,
        pivot = 0.5,
        minOffset = 0,
        maxOffset = 0,
        offset = 0,
    }
    ui.addNode(pTknGfx, nil, 1, "root", fullOrientation, fullOrientation, {
        rotation = 0,
        horizontalScale = 1,
        verticalScale = 1,
        color = colorPreset.white,
        active = true,
    })
end

function ui.createPipelines(pTknGfx, pGlobalBindGroupLayout, pEmptyBindGroupLayout)
    uiRenderPass.createPipelines(pTknGfx, pGlobalBindGroupLayout, pEmptyBindGroupLayout, ui.pVertexFormat, ui.pInstanceFormat)
end

function ui.teardown(pTknGfx)
    ui.removeNode(pTknGfx, ui.rootNode)
    textNode.teardown(pTknGfx)
    imageNode.teardown(pTknGfx)
    uiRenderPass.teardown(pTknGfx)
    tkn.tknDestroyFormatPtr(pTknGfx, ui.pInstanceFormat)
    tkn.tknDestroyFormatPtr(pTknGfx, ui.pVertexFormat)
    ui.pInstanceFormat = nil
    ui.pVertexFormat = nil
    ui.shaderPtrs = nil
    ui.fitModeType = nil
    ui.layoutType = nil
end

-- Focuses node, nil for none, telling the node that loses the focus and the one that gets it
function ui.setFocusedNode(node)
    if ui.focusedNode == node then
        return
    end
    local previousNode = ui.focusedNode
    ui.focusedNode = node
    if previousNode then
        previousNode.onFocusChange(previousNode, false)
    end
    if node then
        node.onFocusChange(node, true)
    end
end

-- The pointer, then the layout, meshes and instances of the nodes, then the glyphs they loaded
function ui.update(pTknGfx, screenWidth, screenHeight)
    local x, y = input.mousePositionNDC.x, input.mousePositionNDC.y
    local mouseState = input.getMouseState(input.mouseCode.left)
    -- A press is the frame the button goes down: it stays down while held. A press released before the frame leaves
    -- only up, as a tap on a trackpad: it is pressed and released in that frame.
    if mouseState ~= input.inputState.idle and ui.previousMouseState ~= input.inputState.down then
        local node = getInteractableNodeAt(ui.rootNode, x, y)
        ui.capturedNode = node
        ui.setFocusedNode(node and node.onFocusChange and node or nil)
    end
    ui.previousMouseState = mouseState
    if ui.capturedNode and not ui.capturedNode.processInput(ui.capturedNode, x, y, mouseState) then
        ui.capturedNode = nil
    end

    local screenWidthDirty = ui.screenWidth ~= screenWidth
    local screenHeightDirty = ui.screenHeight ~= screenHeight
    updateNodeRecursively(pTknGfx, ui.rootNode, screenWidth, screenHeight, screenWidthDirty, screenHeightDirty, false, false, false, false, false)
    ui.screenWidth = screenWidth
    ui.screenHeight = screenHeight
    textNode.update(pTknGfx)
end

-- What the pass has set, so that a node only sets what differs from the node before it
local recordState = {}

local function setRecordState(pTknGfx, pPipeline, pBindGroup, reference)
    if recordState.pPipeline ~= pPipeline then
        tkn.tknSetPipelinePtr(pTknGfx, pPipeline)
        recordState.pPipeline = pPipeline
    end
    if recordState.pBindGroup ~= pBindGroup then
        tkn.tknSetBindGroupPtr(pTknGfx, tkn.PIPELINE_GROUP, pBindGroup)
        recordState.pBindGroup = pBindGroup
    end
    if recordState.reference ~= reference then
        tkn.tknSetStencilReferencePtr(pTknGfx, reference)
        recordState.reference = reference
    end
end

-- The stencil holds how many masks enclose a fragment: a node draws where it equals the masks around it (maskCount). A
-- mask adds 1 where it draws, then, after its children, takes it back with its clear instance. An inactive node's
-- children are inactive too.
local function recordNode(pTknGfx, node, maskCount)
    -- Added since ui.update, as by a widget's update: laid out by the next one
    if node.rect == nil or not node.rect.active then
        return
    end
    local isMask = false
    if node.type == ui.nodeType.textNode then
        setRecordState(pTknGfx, uiRenderPass.pTextPipeline, node.font.pBindGroup, maskCount)
        tkn.tknDrawMeshPtr(pTknGfx, node.pMesh, node.pInstance)
    elseif node.type == ui.nodeType.imageNode then
        isMask = node.mask
        setRecordState(pTknGfx, isMask and uiRenderPass.pMaskPipeline or uiRenderPass.pImagePipeline, node.image.pBindGroup, maskCount)
        tkn.tknDrawMeshPtr(pTknGfx, node.pMesh, node.pInstance)
    end
    for _, child in ipairs(node.children) do
        recordNode(pTknGfx, child, isMask and maskCount + 1 or maskCount)
    end
    if isMask then
        setRecordState(pTknGfx, uiRenderPass.pClearMaskPipeline, node.image.pBindGroup, maskCount + 1)
        tkn.tknDrawMeshPtr(pTknGfx, node.pMesh, node.pClearMaskInstance)
    end
end

-- A pass starts with no pipeline and its stencil reference at 0
function ui.record(pTknGfx, pGlobalBindGroup, pEmptyBindGroup)
    uiRenderPass.begin(pTknGfx, pGlobalBindGroup, pEmptyBindGroup)
    recordState.pPipeline = nil
    recordState.pBindGroup = nil
    recordState.reference = 0
    recordNode(pTknGfx, ui.rootNode, 0)
    tkn.tknEndRenderPassPtr(pTknGfx)
end

function ui.getNodeIndex(node)
    for index, child in ipairs(node.parent.children) do
        if child == node then
            return index
        end
    end
end

-- relativePath has no extension, as tkn.tknCreateTexturePtrWithPath
function ui.loadImage(pTknGfx, relativePath)
    return imageNode.loadImage(pTknGfx, relativePath)
end

function ui.unloadImage(pTknGfx, image)
    imageNode.unloadImage(pTknGfx, image)
end

function ui.loadFont(pTknGfx, relativePath, fontSize, atlasLength, boldStrengths)
    return textNode.loadFont(pTknGfx, relativePath, fontSize, atlasLength, boldStrengths)
end

function ui.unloadFont(pTknGfx, font)
    textNode.unloadFont(pTknGfx, font)
end

function ui.addNode(pTknGfx, parent, index, name, horizontal, vertical, transform)
    local node = addNodeInternal(parent, index, name, horizontal, vertical, transform)
    node.type = ui.nodeType.node
    return node
end

-- onFocusChange(node, focused), if given, makes the node focusable: a press on it focuses it
function ui.addInteractableNode(pTknGfx, processInput, parent, index, name, horizontal, vertical, transform, onFocusChange)
    local node = addNodeInternal(parent, index, name, horizontal, vertical, transform)
    interactableNode.setupNode(processInput, onFocusChange, node)
    return node
end

function ui.addImageNode(pTknGfx, parent, index, name, horizontal, vertical, transform, color, alphaThreshold, fitMode, image, uv, mask)
    local node = addNodeInternal(parent, index, name, horizontal, vertical, transform)
    imageNode.setupNode(pTknGfx, color, alphaThreshold, fitMode, image, uv, ui.pVertexFormat, ui.pInstanceFormat, mask, node)
    return node
end

function ui.setImageOrTextNodeColor(node, color)
    assert(node.type == ui.nodeType.imageNode or node.type == ui.nodeType.textNode, "ui.setImageOrTextNodeColor: node is not an imageNode or textNode")
    node.color = color
    node.colorDirty = true
end

function ui.addTextNode(pTknGfx, parent, index, name, horizontal, vertical, transform, textContent, font, size, color, alphaThreshold, horizontalAlign, verticalAlign, bold)
    local node = addNodeInternal(parent, index, name, horizontal, vertical, transform)
    textNode.setupNode(pTknGfx, textContent, font, size, color, alphaThreshold, horizontalAlign or 0, verticalAlign or 0, bold, ui.pVertexFormat, ui.pInstanceFormat, node)
    return node
end

-- A focused node removed loses its focus first, a captured one the pointer
function ui.removeNode(pTknGfx, node)
    if isInSubtree(ui.focusedNode, node) then
        ui.setFocusedNode(nil)
    end
    if isInSubtree(ui.capturedNode, node) then
        ui.capturedNode = nil
    end
    if node.parent then
        table.remove(node.parent.children, ui.getNodeIndex(node))
    else
        ui.rootNode = nil
    end
    removeNodeRecursively(pTknGfx, node)
    node.children = nil
    node.horizontal = nil
    node.vertical = nil
    node.transform = nil
end

function ui.setTextContent(node, textContent)
    assert(node.type == ui.nodeType.textNode, "ui.setTextContent: node is not a textNode")
    textNode.setTextContent(node, textContent)
end

-- As Tickernel main's: the rect moved by the node's translation, its rotation and scale left out
function ui.rectContainsPoint(rect, xNdc, yNdc)
    local worldX = rect.model[7]
    local worldY = rect.model[8]
    return xNdc >= worldX + rect.horizontal.min and xNdc <= worldX + rect.horizontal.max and yNdc >= worldY + rect.vertical.min and yNdc <= worldY + rect.vertical.max
end

return ui
