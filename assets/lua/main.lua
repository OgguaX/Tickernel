-- Entry script, driven by lua/src/tknLua.c: start / update / stop.
-- Deferred rendering of the voxel model mushroom.tvox, the camera circling it: the geometry pass (voxel.wgsl) writes the
-- G-buffer (albedo, normal), the lighting pass (lighting.wgsl) reads it pixel by pixel and shades the swapchain, then
-- blends a textured overlay (overlay.wgsl) over it as Tickernel main's UI blends.
require("tknConstants")
local voxelConfig = require("voxelConfig")

local main = {}

-- The bind groups by how often they change, as declared by res/wgsl/include/global.wgsl. Every pipeline's layout is
-- {global, pass, pipeline}: a group it leaves unused has the empty layout, and the empty bind group is set there.
local GLOBAL_GROUP = 0
local PASS_GROUP = 1
local PIPELINE_GROUP = 2

-- The fields of the formats (tknCreateFormatPtr), as Tickernel main's: Lua decides the layout, fields packed in order,
-- and the shaders declare it. The Global of global.wgsl, matrices column by column
local globalFields = {
    {name = "view", type = tkn.TKN_TYPE_FLOAT32, count = 16},
    {name = "projection", type = tkn.TKN_TYPE_FLOAT32, count = 16},
    {name = "time", type = tkn.TKN_TYPE_FLOAT32, count = 1},
}
-- The geometry pass's inputs of voxel.wgsl, at @location 0, 1, ... in order: the mesh is the corners of a quad, each
-- instance a Voxel
local quadVertexFields = {
    {name = "corner", type = tkn.TKN_TYPE_FLOAT32, count = 2},
}
local voxelInstanceFields = {
    {name = "position", type = tkn.TKN_TYPE_FLOAT32, count = 3},
    {name = "color", type = tkn.TKN_TYPE_UINT32, count = 1},
    {name = "normalMask", type = tkn.TKN_TYPE_UINT32, count = 1},
}

-- The code of shader `name` in the format the platform runs, compiled from wgslShaders/name.wgsl
local function readShader(assetsPath, name)
    local format = tkn.tknGetShaderFormat()
    local path = assetsPath .. "/" .. format .. "Shaders/" .. name .. "." .. format
    local file = assert(io.open(path, "rb"))
    local code = file:read("a")
    file:close()
    return code
end

-- The voxels of a .tvox (version 2, written by main's tknVoxel.lua) as instances of voxelInstanceFields, centered on the
-- origin. A voxel with no open face is hidden by its neighbors and left out.
local function readTvoxInstances(path)
    local file = assert(io.open(path, "rb"))
    local data = file:read("a")
    file:close()
    local magic, version, sizeX, sizeY, sizeZ, voxelCount, position = string.unpack("<c4I4I4I4I4I4", data)
    assert(magic == "TVOX" and version == 2, path .. " is not a version 2 .tvox")
    local instances = {position = {}, color = {}, normalMask = {}}
    for _ = 1, voxelCount do
        local x, y, z, materialId, normalMask
        x, y, z, materialId, normalMask, position = string.unpack("<I2I2I2I1I4", data, position)
        if normalMask & 0x3F ~= 0 then
            local rgba = voxelConfig[materialId].color -- 0xRRGGBBAA
            local color = (rgba >> 24) | ((rgba >> 16) & 0xFF) << 8 | ((rgba >> 8) & 0xFF) << 16 | (rgba & 0xFF) << 24
            -- The coordinates run from 1 to the size
            local position = instances.position
            position[#position + 1] = x - (sizeX + 1) / 2
            position[#position + 1] = y - (sizeY + 1) / 2
            position[#position + 1] = z - (sizeZ + 1) / 2
            instances.color[#instances.color + 1] = color
            instances.normalMask[#instances.normalMask + 1] = normalMask
        end
    end
    return instances
end

-- The overlay's textures, size x size: a color gradient of alpha 0.75, and a mask of a disc
local function createOverlayTextures(pTknGfx, size)
    local colors = {}
    local mask = {}
    for y = 0, size - 1 do
        for x = 0, size - 1 do
            colors[#colors + 1] = string.pack("BBBB", x * 255 // (size - 1), y * 255 // (size - 1), 255 - x * 255 // (size - 1), 192)
            local dx = x - (size - 1) / 2
            local dy = y - (size - 1) / 2
            mask[#mask + 1] = string.char(dx * dx + dy * dy < (size / 2 - 2) ^ 2 and 255 or 0)
        end
    end
    local pColorTexture = tkn.tknCreateTexturePtr(pTknGfx, tkn.TKN_TEXTURE_FORMAT_RGBA8_UNORM, size, size)
    tkn.tknUpdateTexturePtr(pTknGfx, pColorTexture, 0, 0, size, size, table.concat(colors))
    local pMaskTexture = tkn.tknCreateTexturePtr(pTknGfx, tkn.TKN_TEXTURE_FORMAT_R8_UNORM, size, size)
    tkn.tknUpdateTexturePtr(pTknGfx, pMaskTexture, 0, 0, size, size, table.concat(mask))
    return pColorTexture, pMaskTexture
end

local function cross(a, b)
    return {a[2] * b[3] - a[3] * b[2], a[3] * b[1] - a[1] * b[3], a[1] * b[2] - a[2] * b[1]}
end

local function normalize(v)
    local length = math.sqrt(v[1] * v[1] + v[2] * v[2] + v[3] * v[3])
    return {v[1] / length, v[2] / length, v[3] / length}
end

local function dot(a, b)
    return a[1] * b[1] + a[2] * b[2] + a[3] * b[3]
end

-- The view from eye to the origin, z up, column by column
local function lookAtOrigin(eye)
    local back = normalize(eye)
    local right = normalize(cross({0, 0, 1}, back))
    local up = cross(back, right)
    return {
        right[1], up[1], back[1], 0,
        right[2], up[2], back[2], 0,
        right[3], up[3], back[3], 0,
        -dot(right, eye), -dot(up, eye), -dot(back, eye), 1,
    }
end

-- WebGPU's perspective projection, depth from 0 at near to 1 at far, column by column
local function perspective(fovY, aspect, near, far)
    local f = 1 / math.tan(fovY / 2)
    return {
        f / aspect, 0, 0, 0,
        0, f, 0, 0,
        0, 0, far / (near - far), -1,
        0, 0, near * far / (near - far), 0,
    }
end

function main.start(pTknGfx, assetsPath)
    main.pAlbedoAttachment = tkn.tknCreateAttachmentPtr(pTknGfx, tkn.TKN_TEXTURE_FORMAT_RGBA8_UNORM)
    main.pNormalAttachment = tkn.tknCreateAttachmentPtr(pTknGfx, tkn.TKN_TEXTURE_FORMAT_RGBA16_FLOAT)
    main.pDepthAttachment = tkn.tknCreateAttachmentPtr(pTknGfx, tkn.TKN_TEXTURE_FORMAT_DEPTH32_FLOAT)
    main.pSwapchainAttachment = tkn.tknGetSwapchainAttachmentPtr(pTknGfx)
    -- A quad of two counter-clockwise triangles, a voxel wide
    main.pGlobalFormat = tkn.tknCreateFormatPtr(pTknGfx, globalFields)
    main.pQuadVertexFormat = tkn.tknCreateFormatPtr(pTknGfx, quadVertexFields)
    main.pVoxelInstanceFormat = tkn.tknCreateFormatPtr(pTknGfx, voxelInstanceFields)
    main.pQuadMesh = tkn.tknCreateMeshPtr(pTknGfx, main.pQuadVertexFormat, {corner = {-0.5, -0.5, 0.5, -0.5, 0.5, 0.5, -0.5, 0.5}}, tkn.TKN_INDEX_FORMAT_UINT16, {0, 1, 2, 0, 2, 3})
    main.pVoxelInstance = tkn.tknCreateInstancePtr(pTknGfx, main.pVoxelInstanceFormat, readTvoxInstances(assetsPath .. "/models/mushroom.tvox"))

    main.pVoxelShader = tkn.tknCreateShaderPtr(pTknGfx, readShader(assetsPath, "voxel"))
    main.pLightingShader = tkn.tknCreateShaderPtr(pTknGfx, readShader(assetsPath, "lighting"))
    main.pOverlayShader = tkn.tknCreateShaderPtr(pTknGfx, readShader(assetsPath, "overlay"))
    main.pOverlayColorTexture, main.pOverlayMaskTexture = createOverlayTextures(pTknGfx, 64)
    main.pOverlaySampler = tkn.tknCreateSamplerPtr(pTknGfx, tkn.TKN_FILTER_LINEAR, tkn.TKN_FILTER_LINEAR, tkn.TKN_ADDRESS_MODE_CLAMP_TO_EDGE, tkn.TKN_ADDRESS_MODE_CLAMP_TO_EDGE)

    -- Bind group layouts are reflected from the shaders. The global one is made from every shader, as every pipeline shares it.
    main.pEmptyBindGroupLayout = tkn.tknCreateBindGroupLayoutPtr(pTknGfx, {}, 0)
    main.pEmptyBindGroup = tkn.tknCreateBindGroupPtr(pTknGfx, main.pEmptyBindGroupLayout, {})
    main.pGlobalUniformBuffer = tkn.tknCreateUniformBufferPtr(pTknGfx, main.pGlobalFormat)
    main.pGlobalBindGroupLayout = tkn.tknCreateBindGroupLayoutPtr(pTknGfx, {main.pVoxelShader, main.pLightingShader}, GLOBAL_GROUP)
    main.pGlobalBindGroup = tkn.tknCreateBindGroupPtr(pTknGfx, main.pGlobalBindGroupLayout, {{
        binding = 0,
        pResource = main.pGlobalUniformBuffer,
    }})
    main.pLightingPassBindGroupLayout = tkn.tknCreateBindGroupLayoutPtr(pTknGfx, {main.pLightingShader}, PASS_GROUP)
    main.pLightingPassBindGroup = tkn.tknCreateBindGroupPtr(pTknGfx, main.pLightingPassBindGroupLayout, {{
        binding = 0,
        pResource = main.pAlbedoAttachment,
    }, {
        binding = 1,
        pResource = main.pNormalAttachment,
    }})

    main.pOverlayBindGroupLayout = tkn.tknCreateBindGroupLayoutPtr(pTknGfx, {main.pOverlayShader}, PIPELINE_GROUP)
    main.pOverlayBindGroup = tkn.tknCreateBindGroupPtr(pTknGfx, main.pOverlayBindGroupLayout, {{
        binding = 0,
        pResource = main.pOverlayColorTexture,
    }, {
        binding = 1,
        pResource = main.pOverlayMaskTexture,
    }, {
        binding = 2,
        pResource = main.pOverlaySampler,
    }})

    main.pVoxelPipeline = tkn.tknCreatePipelinePtr(pTknGfx, {
        pShader = main.pVoxelShader,
        vertexEntryPoint = "vsVoxel",
        fragmentEntryPoint = "fsVoxel",
        pVertexFormat = main.pQuadVertexFormat,
        pInstanceFormat = main.pVoxelInstanceFormat,
        bindGroupLayoutPtrs = {main.pGlobalBindGroupLayout, main.pEmptyBindGroupLayout, main.pEmptyBindGroupLayout},
        colorTargets = {{pAttachment = main.pAlbedoAttachment}, {pAttachment = main.pNormalAttachment}},
        cullMode = tkn.TKN_CULL_MODE_NONE,
        pDepthAttachment = main.pDepthAttachment,
        depthWriteEnabled = true,
        depthCompareFunction = tkn.TKN_COMPARE_FUNCTION_LESS,
    })
    main.pLightingPipeline = tkn.tknCreatePipelinePtr(pTknGfx, {
        pShader = main.pLightingShader,
        vertexEntryPoint = "vsLighting",
        fragmentEntryPoint = "fsLighting",
        bindGroupLayoutPtrs = {main.pGlobalBindGroupLayout, main.pLightingPassBindGroupLayout, main.pEmptyBindGroupLayout},
        colorTargets = {{pAttachment = main.pSwapchainAttachment}},
        cullMode = tkn.TKN_CULL_MODE_NONE,
    })
    main.pOverlayPipeline = tkn.tknCreatePipelinePtr(pTknGfx, {
        pShader = main.pOverlayShader,
        vertexEntryPoint = "vsOverlay",
        fragmentEntryPoint = "fsOverlay",
        bindGroupLayoutPtrs = {main.pGlobalBindGroupLayout, main.pLightingPassBindGroupLayout, main.pOverlayBindGroupLayout},
        -- Tickernel main's UI blending: color over the frame by its alpha, the frame's alpha replaced
        colorTargets = {{
            pAttachment = main.pSwapchainAttachment,
            blend = {
                color = {operation = tkn.TKN_BLEND_OPERATION_ADD, srcFactor = tkn.TKN_BLEND_FACTOR_SRC_ALPHA, dstFactor = tkn.TKN_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA},
                alpha = {operation = tkn.TKN_BLEND_OPERATION_ADD, srcFactor = tkn.TKN_BLEND_FACTOR_ONE, dstFactor = tkn.TKN_BLEND_FACTOR_ZERO},
            },
        }},
        cullMode = tkn.TKN_CULL_MODE_NONE,
    })
end

function main.update(pTknGfx, time, width, height)
    local angle = time * 0.5
    tkn.tknUpdateUniformBufferPtr(pTknGfx, main.pGlobalUniformBuffer, {
        view = lookAtOrigin({30 * math.cos(angle), 30 * math.sin(angle), 15}),
        projection = perspective(math.rad(45), width / height, 1, 200),
        time = time,
    })

    tkn.tknBeginRenderPassPtr(pTknGfx, {
        colorAttachments = {{
            pAttachment = main.pAlbedoAttachment,
            loadOp = tkn.TKN_LOAD_OP_CLEAR,
            storeOp = tkn.TKN_STORE_OP_STORE,
            clearColor = {0, 0, 0, 0}, -- Alpha 0 marks the background for the lighting pass
        }, {
            pAttachment = main.pNormalAttachment,
            loadOp = tkn.TKN_LOAD_OP_CLEAR,
            storeOp = tkn.TKN_STORE_OP_STORE,
            clearColor = {0, 0, 0, 0},
        }},
        pDepthAttachment = main.pDepthAttachment,
        depthLoadOp = tkn.TKN_LOAD_OP_CLEAR,
        depthStoreOp = tkn.TKN_STORE_OP_DISCARD,
        depthClearValue = 1,
    })
    tkn.tknSetBindGroupPtr(pTknGfx, GLOBAL_GROUP, main.pGlobalBindGroup)
    tkn.tknSetBindGroupPtr(pTknGfx, PASS_GROUP, main.pEmptyBindGroup)
    tkn.tknSetBindGroupPtr(pTknGfx, PIPELINE_GROUP, main.pEmptyBindGroup)
    tkn.tknSetPipelinePtr(pTknGfx, main.pVoxelPipeline)
    tkn.tknDrawMeshPtr(pTknGfx, main.pQuadMesh, main.pVoxelInstance)
    tkn.tknEndRenderPassPtr(pTknGfx)

    tkn.tknBeginRenderPassPtr(pTknGfx, {
        colorAttachments = {{
            pAttachment = main.pSwapchainAttachment,
            loadOp = tkn.TKN_LOAD_OP_CLEAR,
            storeOp = tkn.TKN_STORE_OP_STORE,
            clearColor = {0, 0, 0, 1},
        }},
    })
    tkn.tknSetBindGroupPtr(pTknGfx, GLOBAL_GROUP, main.pGlobalBindGroup)
    tkn.tknSetBindGroupPtr(pTknGfx, PASS_GROUP, main.pLightingPassBindGroup)
    tkn.tknSetBindGroupPtr(pTknGfx, PIPELINE_GROUP, main.pEmptyBindGroup)
    tkn.tknSetPipelinePtr(pTknGfx, main.pLightingPipeline)
    tkn.tknDrawPtr(pTknGfx, 3) -- Fullscreen triangle
    tkn.tknSetBindGroupPtr(pTknGfx, PIPELINE_GROUP, main.pOverlayBindGroup)
    tkn.tknSetPipelinePtr(pTknGfx, main.pOverlayPipeline)
    tkn.tknDrawPtr(pTknGfx, 6)
    tkn.tknEndRenderPassPtr(pTknGfx)
end

function main.stop(pTknGfx)
    tkn.tknDestroyPipelinePtr(pTknGfx, main.pOverlayPipeline)
    tkn.tknDestroyPipelinePtr(pTknGfx, main.pLightingPipeline)
    tkn.tknDestroyPipelinePtr(pTknGfx, main.pVoxelPipeline)
    tkn.tknDestroyBindGroupPtr(pTknGfx, main.pOverlayBindGroup)
    tkn.tknDestroyBindGroupLayoutPtr(pTknGfx, main.pOverlayBindGroupLayout)
    tkn.tknDestroyBindGroupPtr(pTknGfx, main.pLightingPassBindGroup)
    tkn.tknDestroyBindGroupLayoutPtr(pTknGfx, main.pLightingPassBindGroupLayout)
    tkn.tknDestroyBindGroupPtr(pTknGfx, main.pGlobalBindGroup)
    tkn.tknDestroyBindGroupLayoutPtr(pTknGfx, main.pGlobalBindGroupLayout)
    tkn.tknDestroyUniformBufferPtr(pTknGfx, main.pGlobalUniformBuffer)
    tkn.tknDestroyBindGroupPtr(pTknGfx, main.pEmptyBindGroup)
    tkn.tknDestroyBindGroupLayoutPtr(pTknGfx, main.pEmptyBindGroupLayout)
    tkn.tknDestroySamplerPtr(pTknGfx, main.pOverlaySampler)
    tkn.tknDestroyTexturePtr(pTknGfx, main.pOverlayMaskTexture)
    tkn.tknDestroyTexturePtr(pTknGfx, main.pOverlayColorTexture)
    tkn.tknDestroyShaderPtr(pTknGfx, main.pOverlayShader)
    tkn.tknDestroyShaderPtr(pTknGfx, main.pLightingShader)
    tkn.tknDestroyShaderPtr(pTknGfx, main.pVoxelShader)
    tkn.tknDestroyInstancePtr(pTknGfx, main.pVoxelInstance)
    tkn.tknDestroyMeshPtr(pTknGfx, main.pQuadMesh)
    tkn.tknDestroyFormatPtr(pTknGfx, main.pVoxelInstanceFormat)
    tkn.tknDestroyFormatPtr(pTknGfx, main.pQuadVertexFormat)
    tkn.tknDestroyFormatPtr(pTknGfx, main.pGlobalFormat)
    tkn.tknDestroyAttachmentPtr(pTknGfx, main.pDepthAttachment)
    tkn.tknDestroyAttachmentPtr(pTknGfx, main.pNormalAttachment)
    tkn.tknDestroyAttachmentPtr(pTknGfx, main.pAlbedoAttachment)
end

return main
