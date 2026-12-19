-- A node that draws text, as Tickernel main's textNode.lua: lines broken at "\n" and where they overflow the rect,
-- aligned in it, of glyphs a font (tknFont.c) renders into its atlas as they are first used.
local tkn = require("tkn")
local colorPreset = require("ui.colorPreset")
local uiRenderPass = require("ui.uiRenderPass")
local textNode = {}

function textNode.setup(pTknGfx, assetsPath)
    textNode.pFontLibrary = tkn.tknCreateFontLibraryPtr()
    textNode.pathToFont = {}
    textNode.assetsPath = assetsPath
end

function textNode.teardown(pTknGfx)
    for _, font in pairs(textNode.pathToFont) do
        textNode.unloadFont(pTknGfx, font)
    end
    tkn.tknDestroyFontLibraryPtr(textNode.pFontLibrary, pTknGfx)
    textNode.pFontLibrary = nil
    textNode.pathToFont = nil
    textNode.assetsPath = nil
end

-- Uploads the glyphs the nodes loaded
function textNode.update(pTknGfx)
    for _, font in pairs(textNode.pathToFont) do
        if font.dirty then
            tkn.tknFlushFontPtr(font.pFont, pTknGfx)
            font.dirty = false
        end
    end
end

-- relativePath is one path or a list of them: a glyph comes from the first font that has it. glyphs holds the glyphs
-- loaded by code, false for one no font renders; dirty says the atlas has glyphs to upload.
function textNode.loadFont(pTknGfx, relativePath, fontSize, atlasLength, boldStrengths)
    local fontPaths = {}
    for index, path in ipairs(type(relativePath) == "table" and relativePath or {relativePath}) do
        fontPaths[index] = textNode.assetsPath .. path
    end
    local pathKey = table.concat(fontPaths, "|")
    local font = textNode.pathToFont[pathKey]
    if font == nil then
        font = {
            path = pathKey,
            fontSize = fontSize,
            atlasLength = atlasLength,
            glyphs = {},
            dirty = false,
        }
        font.pFont, font.pTexture, font.maxAscender, font.minDescender = tkn.tknCreateFontPtr(textNode.pFontLibrary, pTknGfx, fontPaths, fontSize, atlasLength, boldStrengths)
        font.pBindGroup = uiRenderPass.createBindGroupPtr(pTknGfx, font.pTexture)
        textNode.pathToFont[pathKey] = font
    end
    return font
end

function textNode.unloadFont(pTknGfx, font)
    textNode.pathToFont[font.path] = nil
    tkn.tknDestroyBindGroupPtr(pTknGfx, font.pBindGroup)
    tkn.tknDestroyFontPtr(textNode.pFontLibrary, font.pFont, pTknGfx)
end

function textNode.setupNode(pTknGfx, textContent, font, size, color, alphaThreshold, horizontalAlign, verticalAlign, bold, pVertexFormat, pInstanceFormat, node)
    -- 32-bit indices: a node may hold more than the 16384 quads of 16-bit ones, bold text 4 per glyph
    node.pMesh = tkn.tknCreateMeshPtr(pTknGfx, pVertexFormat, {position = {}, uv = {}}, tkn.TKN_INDEX_FORMAT_UINT32, {})
    node.pInstance = tkn.tknCreateInstancePtr(pTknGfx, pInstanceFormat, {model0 = {}, model1 = {}, model2 = {}, color = {}, alphaThreshold = {}})
    node.text = textContent
    node.textDirty = true
    node.font = font
    node.size = size
    node.color = color
    node.alphaThreshold = alphaThreshold
    node.horizontalAlign = horizontalAlign
    node.verticalAlign = verticalAlign
    node.bold = bold
    node.type = "textNode"
end

function textNode.teardownNode(pTknGfx, node)
    tkn.tknDestroyInstancePtr(pTknGfx, node.pInstance)
    tkn.tknDestroyMeshPtr(pTknGfx, node.pMesh)
    node.pMesh = nil
    node.pInstance = nil
    node.font = nil
    node.text = ""
    node.size = 0
    node.color = colorPreset.white
    node.horizontalAlign = 0
    node.verticalAlign = 0
    node.bold = false
    node.type = nil
    node.textDirty = nil
end

function textNode.setTextContent(node, textContent)
    if node.text == textContent then
        return
    end
    node.text = textContent
    node.textDirty = true
end

-- The glyph of code, nil if no font renders it. A glyph keeps its place in the atlas: a new one only makes the font
-- dirty, to be flushed.
local function getGlyph(font, code)
    local glyph = font.glyphs[code]
    if glyph == nil then
        local pChar, hasLoaded, x, y, width, height, bearingX, bearingY, advance = tkn.tknLoadChar(font.pFont, code)
        if pChar == nil then
            glyph = false
        else
            if not hasLoaded then
                font.dirty = true
            end
            glyph = {
                x = x,
                y = y,
                width = width,
                height = height,
                bearingX = bearingX,
                bearingY = bearingY,
                advance = advance,
            }
        end
        font.glyphs[code] = glyph
    end
    return glyph or nil
end

function textNode.updateMeshPtr(pTknGfx, node, screenWidth, screenHeight, boundsDirty, screenSizeDirty)
    if not (boundsDirty or screenSizeDirty or node.textDirty) then
        return
    end
    local rect = node.rect
    -- rect.horizontal/vertical.min/max are relative to the pivot
    local rectWidth = rect.horizontal.max - rect.horizontal.min
    local rectHeight = rect.vertical.max - rect.vertical.min
    local left = rect.horizontal.min
    local top = rect.vertical.min

    local font = node.font
    local sizeScale = node.size / font.fontSize
    local scaleX = sizeScale / screenWidth * 2
    local scaleY = sizeScale / screenHeight * 2
    local lineHeight = (font.maxAscender - font.minDescender) * sizeScale / screenHeight * 2
    local atlasScale = 1 / font.atlasLength
    -- Bold is the glyph drawn 4 times, a pixel apart
    local boldOffsetX = node.bold and (1 / screenWidth * 2) or 0
    local boldOffsetY = node.bold and (1 / screenHeight * 2) or 0

    -- First pass: the widths of the lines
    local lineWidths = {0}
    local lineIndex = 1
    local penX = 0
    local lineCharCount = 0
    for _, code in utf8.codes(node.text) do
        if code == 10 then -- \n
            lineWidths[lineIndex] = penX
            lineIndex = lineIndex + 1
            penX = 0
            lineCharCount = 0
        else
            local glyph = getGlyph(font, code)
            if glyph then
                if penX + (glyph.bearingX + glyph.width) * scaleX > rectWidth and lineCharCount > 0 then
                    lineWidths[lineIndex] = penX
                    lineIndex = lineIndex + 1
                    penX = 0
                    lineCharCount = 0
                end
                penX = penX + glyph.advance * scaleX
                lineCharCount = lineCharCount + 1
            end
        end
    end
    lineWidths[lineIndex] = penX
    local lineCount = lineIndex

    -- Second pass: the quads, aligned
    local position = {}
    local uv = {}
    local indices = {}
    local quadCount = 0
    local function addQuad(l, r, t, b, u0, v0, u1, v1)
        local p = quadCount * 8
        position[p + 1], position[p + 2], position[p + 3], position[p + 4] = l, t, r, t
        position[p + 5], position[p + 6], position[p + 7], position[p + 8] = r, b, l, b
        uv[p + 1], uv[p + 2], uv[p + 3], uv[p + 4] = u0, v0, u1, v0
        uv[p + 5], uv[p + 6], uv[p + 7], uv[p + 8] = u1, v1, u0, v1
        local first = quadCount * 4
        local i = quadCount * 6
        indices[i + 1], indices[i + 2], indices[i + 3] = first, first + 1, first + 2
        indices[i + 4], indices[i + 5], indices[i + 6] = first + 2, first + 3, first
        quadCount = quadCount + 1
    end

    local penY = top + (rectHeight - lineCount * lineHeight) * node.verticalAlign + font.maxAscender * scaleY
    lineIndex = 1
    penX = 0
    lineCharCount = 0
    local startX = left + (rectWidth - lineWidths[lineIndex]) * node.horizontalAlign
    for _, code in utf8.codes(node.text) do
        if code == 10 then -- \n
            lineIndex = lineIndex + 1
            penX = 0
            lineCharCount = 0
            penY = penY + lineHeight
            startX = left + (rectWidth - (lineWidths[lineIndex] or 0)) * node.horizontalAlign
        else
            local glyph = getGlyph(font, code)
            if glyph then
                local widthNdc = glyph.width * scaleX
                local bearingXNdc = glyph.bearingX * scaleX
                if penX + bearingXNdc + widthNdc > rectWidth and lineCharCount > 0 then
                    lineIndex = lineIndex + 1
                    penX = 0
                    lineCharCount = 0
                    penY = penY + lineHeight
                    startX = left + (rectWidth - (lineWidths[lineIndex] or 0)) * node.horizontalAlign
                end
                local charLeft = startX + penX + bearingXNdc
                local charRight = charLeft + widthNdc
                local charTop = penY - glyph.bearingY * scaleY
                local charBottom = charTop + glyph.height * scaleY
                local u0, v0 = glyph.x * atlasScale, glyph.y * atlasScale
                local u1, v1 = (glyph.x + glyph.width) * atlasScale, (glyph.y + glyph.height) * atlasScale
                addQuad(charLeft, charRight, charTop, charBottom, u0, v0, u1, v1)
                if node.bold then
                    addQuad(charLeft + boldOffsetX, charRight + boldOffsetX, charTop, charBottom, u0, v0, u1, v1)
                    addQuad(charLeft, charRight, charTop + boldOffsetY, charBottom + boldOffsetY, u0, v0, u1, v1)
                    addQuad(charLeft + boldOffsetX, charRight + boldOffsetX, charTop + boldOffsetY, charBottom + boldOffsetY, u0, v0, u1, v1)
                end
                penX = penX + glyph.advance * scaleX
                lineCharCount = lineCharCount + 1
            end
        end
    end
    -- Written even empty: Tickernel main skipped it then, so text set to "" kept showing the previous one
    tkn.tknUpdateMeshPtr(pTknGfx, node.pMesh, {position = position, uv = uv}, indices)
    node.textDirty = false
end

return textNode
