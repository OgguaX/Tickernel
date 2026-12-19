-- A node that draws a region (uv) of an image, as Tickernel main's imageNode.lua: stretched (normal), 9-sliced, or
-- fitted to cover or to be contained in its rect. A mask's children only draw where it does (ui.lua).
local tkn = require("tkn")
local colorPreset = require("ui.colorPreset")
local uiRenderPass = require("ui.uiRenderPass")
local imageNode = {}

function imageNode.setup(assetsPath)
    imageNode.assetsPath = assetsPath
    imageNode.fitModeType = {
        normal = "normal",
        sliced = "sliced",
        cover = "cover",
        contain = "contain",
    }
    imageNode.pathToImage = {}
end

function imageNode.teardown(pTknGfx)
    for _, image in pairs(imageNode.pathToImage) do
        imageNode.unloadImage(pTknGfx, image)
    end
    imageNode.assetsPath = nil
    imageNode.fitModeType = nil
    imageNode.pathToImage = nil
end

-- relativePath has no extension: tknCreateTexturePtrWithPath takes the format the GPU samples
function imageNode.loadImage(pTknGfx, relativePath)
    local path = imageNode.assetsPath .. relativePath
    local image = imageNode.pathToImage[path]
    if image == nil then
        local pTexture, width, height = tkn.tknCreateTexturePtrWithPath(pTknGfx, path)
        image = {
            pTexture = pTexture,
            width = width,
            height = height,
            path = path,
            pBindGroup = uiRenderPass.createBindGroupPtr(pTknGfx, pTexture),
        }
        imageNode.pathToImage[path] = image
    end
    return image
end

function imageNode.unloadImage(pTknGfx, image)
    imageNode.pathToImage[image.path] = nil
    tkn.tknDestroyBindGroupPtr(pTknGfx, image.pBindGroup)
    tkn.tknDestroyTexturePtr(pTknGfx, image.pTexture)
    image.pBindGroup = nil
    image.pTexture = nil
    image.width = 0
    image.height = 0
    image.path = nil
end

-- A mask draws itself again after its children, transparent, to take itself back from the stencil: the clear instance
function imageNode.setupNode(pTknGfx, color, alphaThreshold, fitMode, image, uv, pVertexFormat, pInstanceFormat, mask, node)
    node.type = "imageNode"
    node.color = color
    node.fitMode = fitMode
    node.image = image
    node.uv = uv
    node.alphaThreshold = alphaThreshold
    node.pMesh = tkn.tknCreateMeshPtr(pTknGfx, pVertexFormat, {position = {}, uv = {}}, tkn.TKN_INDEX_FORMAT_UINT16, {})
    node.pInstance = tkn.tknCreateInstancePtr(pTknGfx, pInstanceFormat, {model0 = {}, model1 = {}, model2 = {}, color = {}, alphaThreshold = {}})
    node.mask = mask
    if mask then
        node.pClearMaskInstance = tkn.tknCreateInstancePtr(pTknGfx, pInstanceFormat, {model0 = {}, model1 = {}, model2 = {}, color = {}, alphaThreshold = {}})
    end
end

function imageNode.teardownNode(pTknGfx, node)
    if node.mask then
        tkn.tknDestroyInstancePtr(pTknGfx, node.pClearMaskInstance)
        node.pClearMaskInstance = nil
    end
    tkn.tknDestroyInstancePtr(pTknGfx, node.pInstance)
    tkn.tknDestroyMeshPtr(pTknGfx, node.pMesh)
    node.image = nil
    node.uv = nil
    node.pMesh = nil
    node.pInstance = nil
    node.mask = nil
    node.fitMode = nil
    node.color = colorPreset.white
    node.alphaThreshold = nil
end

-- A quad of the rect, at left, top, right, bottom, of the region u0, v0, u1, v1
local function updateQuad(pTknGfx, node, left, top, right, bottom, u0, v0, u1, v1)
    tkn.tknUpdateMeshPtr(pTknGfx, node.pMesh, {
        position = {left, top, right, top, right, bottom, left, bottom},
        uv = {u0, v0, u1, v0, u1, v1, u0, v1},
    }, {0, 1, 2, 2, 3, 0})
end

function imageNode.updateMeshPtr(pTknGfx, node, screenWidth, screenHeight, boundsDirty, screenSizeDirty)
    -- A sliced image's borders are pixels, which the rect's bounds follow already: the others fit the screen's aspect
    if not (boundsDirty or (screenSizeDirty and node.fitMode.type ~= imageNode.fitModeType.sliced)) then
        return
    end
    local rect = node.rect
    -- rect.horizontal/vertical.min/max are relative to the pivot
    local left = rect.horizontal.min
    local top = rect.vertical.min
    local right = rect.horizontal.max
    local bottom = rect.vertical.max
    local u0, v0, u1, v1 = node.uv.u0, node.uv.v0, node.uv.u1, node.uv.v1
    if node.fitMode.type == imageNode.fitModeType.normal then
        updateQuad(pTknGfx, node, left, top, right, bottom, u0, v0, u1, v1)
    elseif node.fitMode.type == imageNode.fitModeType.sliced then
        -- 9-slice: 4 x 4 vertices, the borders of padding pixels of both the image and the screen
        local h = node.fitMode.horizontal
        local v = node.fitMode.vertical
        local us = {u0, u0 + h.minPadding / node.image.width, u1 - h.maxPadding / node.image.width, u1}
        local vs = {v0, v0 + v.minPadding / node.image.height, v1 - v.maxPadding / node.image.height, v1}
        local xs = {left, left + h.minPadding / screenWidth * 2, right - h.maxPadding / screenWidth * 2, right}
        local ys = {top, top + v.minPadding / screenHeight * 2, bottom - v.maxPadding / screenHeight * 2, bottom}
        local position = {}
        local uv = {}
        for row = 1, 4 do
            for column = 1, 4 do
                position[#position + 1] = xs[column]
                position[#position + 1] = ys[row]
                uv[#uv + 1] = us[column]
                uv[#uv + 1] = vs[row]
            end
        end
        local indices = {}
        for row = 0, 2 do
            for column = 0, 2 do
                local first = row * 4 + column
                table.move({first, first + 1, first + 5, first + 5, first + 4, first}, 1, 6, #indices + 1, indices)
            end
        end
        tkn.tknUpdateMeshPtr(pTknGfx, node.pMesh, {position = position, uv = uv}, indices)
    else
        local containerWidth = right - left
        local containerHeight = bottom - top
        local containerAspect = containerWidth * screenWidth / (containerHeight * screenHeight)
        local imageAspect = (node.image.width * (u1 - u0)) / (node.image.height * (v1 - v0))
        if node.fitMode.type == imageNode.fitModeType.cover then
            -- The image fills the rect, cropped
            if imageAspect > containerAspect then
                local offset = (u1 - u0) * (1.0 - containerAspect / imageAspect) / 2.0
                u0, u1 = u0 + offset, u1 - offset
            else
                local offset = (v1 - v0) * (1.0 - imageAspect / containerAspect) / 2.0
                v0, v1 = v0 + offset, v1 - offset
            end
        elseif node.fitMode.type == imageNode.fitModeType.contain then
            -- As Tickernel main's: the region grows to the rect's aspect, clamped at the image's edges
            if imageAspect > containerAspect then
                local newHeight = ((containerWidth * screenWidth / 2.0) / imageAspect) / screenHeight * 2.0
                local offset = (newHeight - containerHeight) / 2.0
                v0, v1 = v0 + offset, v1 - offset
            else
                local newWidth = (containerHeight * screenHeight / 2.0) * imageAspect / screenWidth * 2.0
                local offset = (newWidth - containerWidth) / 2.0
                u0, u1 = u0 + offset, u1 - offset
            end
        else
            error("Unknown fitMode type: " .. tostring(node.fitMode.type))
        end
        updateQuad(pTknGfx, node, left, top, right, bottom, u0, v0, u1, v1)
    end
end

-- Writes the node's instance, and the clear instance of a mask: transparent, so it only takes the mask back
function imageNode.updateInstancePtr(pTknGfx, node, writeInstance, model, color)
    writeInstance(pTknGfx, node.pInstance, model, color, node.alphaThreshold)
    if node.mask then
        writeInstance(pTknGfx, node.pClearMaskInstance, model, colorPreset.transparent, node.alphaThreshold)
    end
end

return imageNode
