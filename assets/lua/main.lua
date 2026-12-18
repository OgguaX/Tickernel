-- Entry script, driven by lua/src/tknLua.c: start / update / stop.
-- Deferred rendering of the voxel model mushroom.tvox, the camera circling it: the geometry pass (voxel.wgsl) writes the
-- G-buffer (albedo, normal), the lighting pass (lighting.wgsl) reads it pixel by pixel and shades the swapchain.
require("tknConstants")
local voxelConfig = require("voxelConfig")

local main = {}

-- The bind groups by how often they change, as declared by res/wgsl/include/global.wgsl. Every pipeline's layout is
-- {global, pass, pipeline}: a group it leaves unused has the empty layout, and the empty bind group is set there.
local GLOBAL_GROUP = 0
local PASS_GROUP = 1
local PIPELINE_GROUP = 2

-- The data layouts of the geometry pass, defined here as in WebGPU, not by the shader: the shader only names the
-- @locations it reads. The mesh is the corners of a quad, each instance a Voxel of voxel.wgsl.
local quadVertexBufferLayout = {
    arrayStride = 8,
    {shaderLocation = 0, format = tkn.TKN_VERTEX_FORMAT_FLOAT32X2, offset = 0}, -- corner
}
local voxelInstanceBufferLayout = {
    arrayStride = 20,
    {shaderLocation = 1, format = tkn.TKN_VERTEX_FORMAT_FLOAT32X3, offset = 0}, -- position
    {shaderLocation = 2, format = tkn.TKN_VERTEX_FORMAT_UINT32, offset = 12}, -- color
    {shaderLocation = 3, format = tkn.TKN_VERTEX_FORMAT_UINT32, offset = 16}, -- normalMask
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

-- The voxels of a .tvox (version 2, written by main's tknVoxel.lua) as instances of voxelInstanceBufferLayout, centered
-- on the origin. A voxel with no open face is hidden by its neighbors and left out.
local function readTvoxInstances(path)
    local file = assert(io.open(path, "rb"))
    local data = file:read("a")
    file:close()
    local magic, version, sizeX, sizeY, sizeZ, voxelCount, position = string.unpack("<c4I4I4I4I4I4", data)
    assert(magic == "TVOX" and version == 2, path .. " is not a version 2 .tvox")
    local instances = {}
    for _ = 1, voxelCount do
        local x, y, z, materialId, normalMask
        x, y, z, materialId, normalMask, position = string.unpack("<I2I2I2I1I4", data, position)
        if normalMask & 0x3F ~= 0 then
            local rgba = voxelConfig[materialId].color -- 0xRRGGBBAA
            local color = (rgba >> 24) | ((rgba >> 16) & 0xFF) << 8 | ((rgba >> 8) & 0xFF) << 16 | (rgba & 0xFF) << 24
            -- The coordinates run from 1 to the size
            instances[#instances + 1] = string.pack("<fffI4I4", x - (sizeX + 1) / 2, y - (sizeY + 1) / 2, z - (sizeZ + 1) / 2, color, normalMask)
        end
    end
    return table.concat(instances), #instances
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

-- The Global of global.wgsl: matrices column by column, as WGSL stores them. The view looks from eye at the origin, z up;
-- the projection is WebGPU's, depth from 0 at near to 1 at far.
local function packGlobal(eye, aspect, time)
    local back = normalize(eye)
    local right = normalize(cross({0, 0, 1}, back))
    local up = cross(back, right)
    local f = 1 / math.tan(math.rad(45) / 2)
    local near, far = 1, 200
    return string.pack("<" .. string.rep("f", 33),
        right[1], up[1], back[1], 0,
        right[2], up[2], back[2], 0,
        right[3], up[3], back[3], 0,
        -dot(right, eye), -dot(up, eye), -dot(back, eye), 1,
        f / aspect, 0, 0, 0,
        0, f, 0, 0,
        0, 0, far / (near - far), -1,
        0, 0, near * far / (near - far), 0,
        time)
end

function main.start(pTknGfx, assetsPath)
    main.pAlbedoAttachment = tkn.tknCreateAttachmentPtr(pTknGfx, tkn.TKN_TEXTURE_FORMAT_RGBA8_UNORM)
    main.pNormalAttachment = tkn.tknCreateAttachmentPtr(pTknGfx, tkn.TKN_TEXTURE_FORMAT_RGBA16_FLOAT)
    main.pDepthAttachment = tkn.tknCreateAttachmentPtr(pTknGfx, tkn.TKN_TEXTURE_FORMAT_DEPTH32_FLOAT)
    main.pSwapchainAttachment = tkn.tknGetSwapchainAttachmentPtr(pTknGfx)
    -- A quad of two counter-clockwise triangles, a voxel wide
    main.pQuadMesh = tkn.tknCreateMeshPtr(pTknGfx, string.pack("<ffffffff", -0.5, -0.5, 0.5, -0.5, 0.5, 0.5, -0.5, 0.5), tkn.TKN_INDEX_FORMAT_UINT16, string.pack("<I2I2I2I2I2I2", 0, 1, 2, 0, 2, 3), 6)
    main.pVoxelInstance = tkn.tknCreateInstancePtr(pTknGfx, readTvoxInstances(assetsPath .. "/models/mushroom.tvox"))

    main.pVoxelShader = tkn.tknCreateShaderPtr(pTknGfx, readShader(assetsPath, "voxel"))
    main.pLightingShader = tkn.tknCreateShaderPtr(pTknGfx, readShader(assetsPath, "lighting"))

    -- Bind group layouts are reflected from the shaders. The global one is made from every shader, as every pipeline shares it.
    main.pEmptyBindGroupLayout = tkn.tknCreateBindGroupLayoutPtr(pTknGfx, {}, 0)
    main.pEmptyBindGroup = tkn.tknCreateBindGroupPtr(pTknGfx, main.pEmptyBindGroupLayout, {})
    main.pGlobalUniformBuffer = tkn.tknCreateUniformBufferPtr(pTknGfx, 144) -- Global: two mat4x4f and an f32, rounded up to 16 bytes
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

    main.pVoxelPipeline = tkn.tknCreatePipelinePtr(pTknGfx, {
        pShader = main.pVoxelShader,
        vertexEntryPoint = "vsVoxel",
        fragmentEntryPoint = "fsVoxel",
        vertexBufferLayout = quadVertexBufferLayout,
        instanceBufferLayout = voxelInstanceBufferLayout,
        bindGroupLayoutPtrs = {main.pGlobalBindGroupLayout, main.pEmptyBindGroupLayout, main.pEmptyBindGroupLayout},
        colorAttachmentPtrs = {main.pAlbedoAttachment, main.pNormalAttachment},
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
        colorAttachmentPtrs = {main.pSwapchainAttachment},
        cullMode = tkn.TKN_CULL_MODE_NONE,
    })
end

function main.update(pTknGfx, time, width, height)
    local angle = time * 0.5
    tkn.tknUpdateUniformBufferPtr(pTknGfx, main.pGlobalUniformBuffer, packGlobal({30 * math.cos(angle), 30 * math.sin(angle), 15}, width / height, time))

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
    tkn.tknEndRenderPassPtr(pTknGfx)
end

function main.stop(pTknGfx)
    tkn.tknDestroyPipelinePtr(pTknGfx, main.pLightingPipeline)
    tkn.tknDestroyPipelinePtr(pTknGfx, main.pVoxelPipeline)
    tkn.tknDestroyBindGroupPtr(pTknGfx, main.pLightingPassBindGroup)
    tkn.tknDestroyBindGroupLayoutPtr(pTknGfx, main.pLightingPassBindGroupLayout)
    tkn.tknDestroyBindGroupPtr(pTknGfx, main.pGlobalBindGroup)
    tkn.tknDestroyBindGroupLayoutPtr(pTknGfx, main.pGlobalBindGroupLayout)
    tkn.tknDestroyUniformBufferPtr(pTknGfx, main.pGlobalUniformBuffer)
    tkn.tknDestroyBindGroupPtr(pTknGfx, main.pEmptyBindGroup)
    tkn.tknDestroyBindGroupLayoutPtr(pTknGfx, main.pEmptyBindGroupLayout)
    tkn.tknDestroyShaderPtr(pTknGfx, main.pLightingShader)
    tkn.tknDestroyShaderPtr(pTknGfx, main.pVoxelShader)
    tkn.tknDestroyInstancePtr(pTknGfx, main.pVoxelInstance)
    tkn.tknDestroyMeshPtr(pTknGfx, main.pQuadMesh)
    tkn.tknDestroyAttachmentPtr(pTknGfx, main.pDepthAttachment)
    tkn.tknDestroyAttachmentPtr(pTknGfx, main.pNormalAttachment)
    tkn.tknDestroyAttachmentPtr(pTknGfx, main.pAlbedoAttachment)
end

return main
