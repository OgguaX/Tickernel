local ui = require("ui.ui")
local tknWidgetConfig = require("engine.widgets.tknWidgetConfig")
local tknDropdownWidget = require("engine.widgets.tknDropdownWidget")
local tknImageNode = require("engine.widgets.tknImageNode")
local uiInspectorPanel = require("engine.panels.uiInspectorPanel")
local luaInspectorPanel = require("engine.panels.luaInspectorPanel")
local editorPanel = {}

function editorPanel.create(pTknGfx, editorRootNode)
    local panel = {}
    panel.topBarBackgroundNode = tknImageNode.addNode(pTknGfx, "editorPanelBackgroundNode", editorRootNode, 1, tknWidgetConfig.fullRelativeOrientation, {
        type = ui.layoutType.anchored,
        anchor = 0,
        pivot = 0,
        length = tknWidgetConfig.largeInteractableWidth + (2 * tknWidgetConfig.defaultSpacing),
        offset = 0,
    }, tknWidgetConfig.defaultTransform, tknWidgetConfig.color.semiDarker, false, false)

    local closeLastPanel = function(widget)
        if panel.uiInspectorPanel then
            uiInspectorPanel.destroy(pTknGfx, panel.uiInspectorPanel)
            panel.uiInspectorPanel = nil
        end
        if panel.debugInspectorPanel then
            luaInspectorPanel.destroy(pTknGfx, panel.debugInspectorPanel)
            panel.debugInspectorPanel = nil
        end
    end

    local dropdownItems = {{
        name = "\xef\x98\x99 Game",
        onSelect = function(widget)
            print("Add Game Inspector selected")
            closeLastPanel(widget)
        end,
    }, {
        name = "\xef\x85\x88 Debug",
        onSelect = function(widget)
            print("Add Debug Inspector selected")
            closeLastPanel(widget)
            panel.debugInspectorPanel = luaInspectorPanel.create(pTknGfx, panel.contentNode, 1)

        end,
    }, {
        name = "\xef\x8b\x86 UI Inspector",
        onSelect = function(widget)
            closeLastPanel(widget)
            panel.uiInspectorPanel = uiInspectorPanel.create(pTknGfx, panel.contentNode, 1)
        end,
    } -- {
    --     name = "\xee\xb5\x95 Asset Browser",
    --     onSelect = function(widget)
    --         print("Add Asset Browser selected")
    --         closeLastPanel(widget)
    --     end,
    -- },
    -- {
    --     name = "\xef\x87\xb9 Console",
    --     onSelect = function(widget)
    --         print("Add Console selected")
    --         closeLastPanel(widget)
    --     end,
    -- }
    }

    panel.topBarDropdownWidget = tknDropdownWidget.add(pTknGfx, "editorPanelDropdownWidget", panel.topBarBackgroundNode, 1, {
        type = ui.layoutType.anchored,
        anchor = 0,
        pivot = 0,
        length = 512,
        offset = tknWidgetConfig.defaultSpacing,
    }, {
        type = ui.layoutType.anchored,
        anchor = 0.5,
        pivot = 0.5,
        length = tknWidgetConfig.largeInteractableWidth,
        offset = 0,
    }, dropdownItems)

    panel.contentNode = ui.addNode(pTknGfx, editorRootNode, 1, "editorPanelContentNode", {
        type = ui.layoutType.relative,
        pivot = 0.5,
        minOffset = 0,
        maxOffset = 0,
        offset = 0,
    }, {
        type = ui.layoutType.relative,
        pivot = 0.5,
        minOffset = tknWidgetConfig.largeInteractableWidth + (2 * tknWidgetConfig.defaultSpacing),
        maxOffset = 0,
        offset = 0,
    }, tknWidgetConfig.defaultTransform)


    return panel
end

function editorPanel.destroy(pTknGfx, panel)
    tknDropdownWidget.remove(pTknGfx, panel.topBarDropdownWidget)
    panel.topBarDropdownWidget = nil
    uiInspectorPanel.destroy(pTknGfx, panel.uiInspectorPanel)
    panel.uiInspectorPanel = nil
    if panel.debugInspectorPanel then
        luaInspectorPanel.destroy(pTknGfx, panel.debugInspectorPanel)
        panel.debugInspectorPanel = nil
    end
    ui.removeNode(pTknGfx, panel.contentNode)
    panel.contentNode = nil
    ui.removeNode(pTknGfx, panel.topBarBackgroundNode)
    panel.topBarBackgroundNode = nil
end

return editorPanel
