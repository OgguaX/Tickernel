local ui = require("ui.ui")
local input = require("input")
local tknWidgetConfig = require("engine.widgets.tknWidgetConfig")
local tknImageNode = require("engine.widgets.tknImageNode")
local tknTextNode = require("engine.widgets.tknTextNode")
local tknInputFieldWidget = {}

-- UTF-8 helpers: cursorPos is byte count before cursor (0 = before first char)
local function utf8PrevPos(text, pos)
    if pos <= 0 then
        return 0
    end
    local i = pos
    while i > 1 and string.byte(text, i) >= 0x80 and string.byte(text, i) < 0xC0 do
        i = i - 1
    end
    return i - 1
end

local function utf8NextPos(text, pos)
    if pos >= #text then
        return #text
    end
    local b = string.byte(text, pos + 1)
    if b < 0x80 then
        return pos + 1
    elseif b < 0xE0 then
        return pos + 2
    elseif b < 0xF0 then
        return pos + 3
    else
        return pos + 4
    end
end

-- Focused by a press on it (ui.lua), until a press elsewhere, Enter or Escape: the focused one takes the text typed
function tknInputFieldWidget.add(pTknGfx, name, parent, index, horizontal, vertical, placeholder, onValueChange)
    local widget = {}
    widget.text = ""
    widget.placeholder = placeholder or ""
    widget.isFocused = false
    widget.onValueChange = onValueChange
    widget.cursorVisible = true
    widget.cursorPos = 0

    -- Holds the pointer while pressed, as a button
    local processInput = function(node, xNdc, yNdc, inputState)
        tknWidgetConfig.updateClickWidgetColor(node, xNdc, yNdc, inputState)
        return inputState == input.inputState.down
    end
    local onFocusChange = function(node, focused)
        widget.isFocused = focused
        widget.cursorVisible = focused
        input.imeEnabled = focused
        if focused then
            tknInputFieldWidget.focusedWidget = widget
            widget.focusText = widget.text -- What Escape restores
            widget.cursorPos = #widget.text
            widget.focusFrame = nil
        elseif tknInputFieldWidget.focusedWidget == widget then
            tknInputFieldWidget.focusedWidget = nil
        end
        tknInputFieldWidget.refreshDisplay(widget)
    end

    widget.inputFieldNode = ui.addInteractableNode(pTknGfx, processInput, parent, index, name, horizontal, vertical, tknWidgetConfig.defaultTransform, onFocusChange)

    widget.backgroundNode = tknImageNode.addNode(pTknGfx, "inputFieldBackground", widget.inputFieldNode, 1, tknWidgetConfig.fullRelativeOrientation, tknWidgetConfig.fullRelativeOrientation, tknWidgetConfig.defaultTransform, tknWidgetConfig.color.semiDark, false, true)

    widget.textNode = tknTextNode.add(pTknGfx, "inputFieldText", widget.backgroundNode, 1, tknWidgetConfig.paddedRelativeOrientation, tknWidgetConfig.fullRelativeOrientation, tknWidgetConfig.defaultTransform, widget.placeholder, tknWidgetConfig.normalFontSize, tknWidgetConfig.color.semiLighter, 0, 0.5, false)

    return widget
end

-- Removing its node takes its focus (ui.removeNode)
function tknInputFieldWidget.remove(pTknGfx, widget)
    ui.removeNode(pTknGfx, widget.inputFieldNode)
    widget.inputFieldNode = nil
    widget.backgroundNode = nil
    widget.textNode = nil
end

function tknInputFieldWidget.setFocused(widget, focused)
    if focused then
        ui.setFocusedNode(widget.inputFieldNode)
    elseif ui.focusedNode == widget.inputFieldNode then
        ui.setFocusedNode(nil)
    end
end

function tknInputFieldWidget.setText(widget, text)
    widget.text = text
    widget.cursorPos = #text
    tknInputFieldWidget.refreshDisplay(widget)
    if widget.onValueChange then
        widget.onValueChange(widget, text)
    end
end

function tknInputFieldWidget.refreshDisplay(widget)
    local displayText
    if widget.isFocused then
        local before = string.sub(widget.text, 1, widget.cursorPos)
        local after = string.sub(widget.text, widget.cursorPos + 1)
        if widget.cursorVisible then
            displayText = before .. "|" .. after
        else
            displayText = #widget.text > 0 and widget.text or " "
        end
    else
        if #widget.text > 0 then
            displayText = widget.text
        else
            displayText = widget.placeholder
        end
    end
    ui.setTextContent(widget.textNode, displayText)
end

function tknInputFieldWidget.update(frameCount)
    if tknInputFieldWidget.focusedWidget == nil then
        return
    end
    local widget = tknInputFieldWidget.focusedWidget

    -- Handle IME text input: insert at cursor
    if #input.inputText > 0 then
        widget.text = string.sub(widget.text, 1, widget.cursorPos) .. input.inputText .. string.sub(widget.text, widget.cursorPos + 1)
        widget.cursorPos = widget.cursorPos + #input.inputText
        widget.focusFrame = frameCount
        if widget.onValueChange then
            widget.onValueChange(widget, widget.text)
        end
    end

    -- Handle backspace: delete char before cursor
    if input.getKeyState(input.keyCode.backspace) == input.inputState.up then
        if widget.cursorPos > 0 then
            local prevPos = utf8PrevPos(widget.text, widget.cursorPos)
            widget.text = string.sub(widget.text, 1, prevPos) .. string.sub(widget.text, widget.cursorPos + 1)
            widget.cursorPos = prevPos
            widget.focusFrame = frameCount
            if widget.onValueChange then
                widget.onValueChange(widget, widget.text)
            end
        end
    end

    -- Handle left/right arrow keys
    if input.getKeyState(input.keyCode.left) == input.inputState.up then
        widget.cursorPos = utf8PrevPos(widget.text, widget.cursorPos)
        widget.focusFrame = frameCount
    end
    if input.getKeyState(input.keyCode.right) == input.inputState.up then
        widget.cursorPos = utf8NextPos(widget.text, widget.cursorPos)
        widget.focusFrame = frameCount
    end

    -- Handle enter: confirm and unfocus
    if input.getKeyState(input.keyCode.enter) == input.inputState.up then
        tknInputFieldWidget.setFocused(widget, false)
        return
    end

    -- Handle escape: cancel the edit, back to the text at the focus, and unfocus
    if input.getKeyState(input.keyCode.escape) == input.inputState.up then
        if widget.text ~= widget.focusText then
            widget.text = widget.focusText
            if widget.onValueChange then
                widget.onValueChange(widget, widget.text)
            end
        end
        tknInputFieldWidget.setFocused(widget, false)
        return
    end

    -- The cursor blinks from the focus or the last edit on, shown first
    widget.focusFrame = widget.focusFrame or frameCount
    widget.cursorVisible = (frameCount - widget.focusFrame) // 30 % 2 == 0
    tknInputFieldWidget.refreshDisplay(widget)
end

return tknInputFieldWidget
