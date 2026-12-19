local ui = require("ui.ui")
local input = require("input")
local tknWidgetConfig = require("engine.widgets.tknWidgetConfig")
local tknDragWidget = require("engine.widgets.tknDragWidget")
local tknImageNode = require("engine.widgets.tknImageNode")
local tknTextNode = require("engine.widgets.tknTextNode")
local tknWindowWidget = {}

function tknWindowWidget.add(pTknGfx, name, parent, index, horizontal, vertical, title)
    local widget = {}
    local defaultTransform = {
        rotation = 0,
        horizontalScale = 1,
        verticalScale = 1,
        color = nil,
        active = true,
    }
    widget.dragWidget = tknDragWidget.add(pTknGfx, "windowDragWidget", parent, index, horizontal, vertical)

    local relativeOrientation = {
        type = ui.layoutType.relative,
        pivot = 0.5,
        minOffset = 0,
        maxOffset = 0,
        offset = 0,
    }
    local paddedRelativeOrientation = {
        type = ui.layoutType.relative,
        pivot = 0.5,
        minOffset = tknWidgetConfig.defaultSpacing,
        maxOffset = -tknWidgetConfig.defaultSpacing,
        offset = 0,
    }
    local dragEdgePaddedRelativeOrientation = {
        type = ui.layoutType.relative,
        pivot = 0.5,
        minOffset = tknWidgetConfig.roundedCornerRadius,
        maxOffset = -tknWidgetConfig.roundedCornerRadius,
        offset = 0,
    }
    local leftDragEdgeNode = ui.addInteractableNode(pTknGfx, function(node, xNdc, yNdc, inputState)
        tknWidgetConfig.updateDragWidgetColor(node, xNdc, yNdc, inputState)
        if inputState == input.inputState.down then

            return true
        elseif inputState == input.inputState.up then

            return false
        else

            return false
        end
    end, widget.dragWidget.backgroundNode, 1, "leftDragEdgeNode", {
        type = ui.layoutType.anchored,
        anchor = 0,
        pivot = 0,
        length = tknWidgetConfig.defaultDragEdgeWidth,
        offset = 0,
    }, dragEdgePaddedRelativeOrientation, defaultTransform)

    tknImageNode.addNode(pTknGfx, "leftDragEdgeImage", leftDragEdgeNode, 1, relativeOrientation, relativeOrientation, defaultTransform, tknWidgetConfig.color.semiDark, false, false)

    local rightDragEdgeNode = ui.addInteractableNode(pTknGfx, function(node, xNdc, yNdc, inputState)
        tknWidgetConfig.updateDragWidgetColor(node, xNdc, yNdc, inputState)
        if inputState == input.inputState.down then
            return true
        elseif inputState == input.inputState.up then
            return false
        else
            return false
        end
    end, widget.dragWidget.backgroundNode, 2, "rightDragEdgeNode", {
        type = ui.layoutType.anchored,
        anchor = 1,
        pivot = 1,
        length = tknWidgetConfig.defaultDragEdgeWidth,
        offset = 0,
    }, dragEdgePaddedRelativeOrientation, defaultTransform)

    tknImageNode.addNode(pTknGfx, "rightDragEdgeImage", rightDragEdgeNode, 1, relativeOrientation, relativeOrientation, defaultTransform, tknWidgetConfig.color.semiDark, false, false)

    local topDragEdgeNode = ui.addInteractableNode(pTknGfx, function(node, xNdc, yNdc, inputState)
        tknWidgetConfig.updateDragWidgetColor(node, xNdc, yNdc, inputState)
        if inputState == input.inputState.down then
            return true
        elseif inputState == input.inputState.up then
            return false
        else
            return false
        end
    end, widget.dragWidget.backgroundNode, 3, "topDragEdgeNode", dragEdgePaddedRelativeOrientation, {
        type = ui.layoutType.anchored,
        anchor = 0,
        pivot = 0,
        length = tknWidgetConfig.defaultDragEdgeWidth,
        offset = 0,
    }, defaultTransform)

    tknImageNode.addNode(pTknGfx, "topDragEdgeImage", topDragEdgeNode, 1, relativeOrientation, relativeOrientation, defaultTransform, tknWidgetConfig.color.semiDark, false, false)

    local bottomDragEdgeNode = ui.addInteractableNode(pTknGfx, function(node, xNdc, yNdc, inputState)
        tknWidgetConfig.updateDragWidgetColor(node, xNdc, yNdc, inputState)
        if inputState == input.inputState.down then
            return true
        elseif inputState == input.inputState.up then
            return false
        else
            return false
        end
    end, widget.dragWidget.backgroundNode, 4, "bottomDragEdgeNode", dragEdgePaddedRelativeOrientation, {
        type = ui.layoutType.anchored,
        anchor = 1,
        pivot = 1,
        length = tknWidgetConfig.defaultDragEdgeWidth,
        offset = 0,
    }, defaultTransform)

    tknImageNode.addNode(pTknGfx, "bottomDragEdgeImage", bottomDragEdgeNode, 1, relativeOrientation, relativeOrientation, defaultTransform, tknWidgetConfig.color.semiDark, false, false)

    local innerRelativeOrientation = {
        type = ui.layoutType.relative,
        pivot = 0.5,
        minOffset = tknWidgetConfig.defaultDragEdgeWidth,
        maxOffset = -tknWidgetConfig.defaultDragEdgeWidth,
        offset = 0,
    }
    local innerParentNode = ui.addNode(pTknGfx, widget.dragWidget.backgroundNode, 5, "innerParentNode", innerRelativeOrientation, innerRelativeOrientation, defaultTransform)
    local titleBackgroundNode = tknImageNode.addNode(pTknGfx, "titleBackgroundNode", innerParentNode, 1, relativeOrientation, {
        type = ui.layoutType.anchored,
        anchor = 0,
        pivot = 0,
        length = tknWidgetConfig.smallInteractableWidth + tknWidgetConfig.defaultSpacing * 2,
        offset = 0,
    }, defaultTransform, tknWidgetConfig.color.semiDarker, false, true)

    widget.titleNode = tknTextNode.add(pTknGfx, "titleNode", titleBackgroundNode, 1, paddedRelativeOrientation, relativeOrientation, defaultTransform, title or "Window Title", tknWidgetConfig.normalFontSize, tknWidgetConfig.color.semiLighter, 0, 0.5, false)

    widget.contentNode = ui.addNode(pTknGfx, innerParentNode, 2, "contentNode", relativeOrientation, {
        type = ui.layoutType.relative,
        pivot = 0.5,
        minOffset = tknWidgetConfig.smallInteractableWidth + tknWidgetConfig.defaultSpacing * 2,
        maxOffset = 0,
        offset = 0,
    }, defaultTransform)

    return widget
end

function tknWindowWidget.remove(pTknGfx, widget)
    tknDragWidget.remove(pTknGfx, widget.dragWidget)
    widget.dragWidget = nil
    widget.titleNode = nil
    widget.contentNode = nil
end

return tknWindowWidget
