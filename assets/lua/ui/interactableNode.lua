-- A node that takes the pointer, as Tickernel main's interactableNode.lua. processInput(node, xNdc, yNdc, mouseState) is
-- called from the press on it until it returns false; onFocusChange(node, focused), if set, makes it focusable (ui.lua).
local interactableNode = {}

function interactableNode.setupNode(processInput, onFocusChange, node)
    node.type = "interactableNode"
    node.transform.color = nil
    node.processInput = processInput
    node.onFocusChange = onFocusChange
end

function interactableNode.teardownNode(node)
    node.type = nil
    node.processInput = nil
    node.onFocusChange = nil
    node.transform.color = nil
end

return interactableNode
