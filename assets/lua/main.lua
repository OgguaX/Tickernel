-- Entry script, driven by lua/src/tknLua.c: start / update / stop.
-- Deferred rendering of three instances of a triangle: the geometry pass writes the G-buffer (albedo, normal),
-- the lighting pass reads it pixel by pixel and shades the swapchain.
require("tknConstants")

local main = {}

-- The data layouts of the geometry pass, defined here as in WebGPU, not by the shader: the shader only names the
-- @locations it reads. A GeometryVertex of deferred.wgsl is position, normal and albedo; a GeometryInstance offset and scale.
local geometryVertexBufferLayout = {
    arrayStride = 36,
    {shaderLocation = 0, format = tkn.TKN_VERTEX_FORMAT_FLOAT32X3, offset = 0}, -- position
    {shaderLocation = 1, format = tkn.TKN_VERTEX_FORMAT_FLOAT32X3, offset = 12}, -- normal
    {shaderLocation = 2, format = tkn.TKN_VERTEX_FORMAT_FLOAT32X3, offset = 24}, -- albedo
}
local geometryInstanceBufferLayout = {
    arrayStride = 16,
    {shaderLocation = 3, format = tkn.TKN_VERTEX_FORMAT_FLOAT32X3, offset = 0}, -- offset
    {shaderLocation = 4, format = tkn.TKN_VERTEX_FORMAT_FLOAT32, offset = 12}, -- scale
}

-- A vertex of geometryVertexBufferLayout. The normal leans away from the center, so the moving light shades across the triangle.
local function packGeometryVertex(x, y, r, g, b)
    local length = math.sqrt(x * x + y * y + 1)
    return string.pack("<fffffffff", x, y, 0, x / length, y / length, 1 / length, r, g, b)
end

-- Instances of geometryInstanceBufferLayout: three triangles breathing out of step
local function packGeometryInstances(time)
    local instances = {}
    for instanceIndex, offset in ipairs({{0.0, 0.35}, {-0.45, -0.35}, {0.45, -0.35}}) do
        local scale = 0.45 + 0.1 * math.sin(time * 2 + instanceIndex * 2)
        instances[instanceIndex] = string.pack("<ffff", offset[1], offset[2], 0, scale)
    end
    return table.concat(instances), #instances
end

-- The code of shader `name` in the format the platform runs, compiled from wgslShaders/name.wgsl
local function readShader(assetsPath, name)
    local format = tkn.tknGetShaderFormat()
    local path = assetsPath .. "/" .. format .. "Shaders/" .. name .. "." .. format
    local file = assert(io.open(path, "rb"))
    local code = file:read("a")
    file:close()
    return code
end

function main.start(pTknGfx, assetsPath)
    main.pAlbedoAttachment = tkn.tknCreateAttachmentPtr(pTknGfx, tkn.TKN_TEXTURE_FORMAT_RGBA8_UNORM)
    main.pNormalAttachment = tkn.tknCreateAttachmentPtr(pTknGfx, tkn.TKN_TEXTURE_FORMAT_RGBA16_FLOAT)
    main.pSwapchainAttachment = tkn.tknGetSwapchainAttachmentPtr(pTknGfx)
    main.pTriangleMesh = tkn.tknCreateMeshPtr(pTknGfx,
        packGeometryVertex(0.0, 0.7, 1.0, 0.3, 0.3) .. packGeometryVertex(-0.7, -0.6, 0.3, 1.0, 0.3) .. packGeometryVertex(0.7, -0.6, 0.3, 0.3, 1.0),
        tkn.TKN_INDEX_FORMAT_UINT16, string.pack("<I2I2I2", 0, 1, 2), 3)
    main.pTriangleInstance = tkn.tknCreateInstancePtr(pTknGfx, packGeometryInstances(0))

    main.pShader = tkn.tknCreateShaderPtr(pTknGfx, readShader(assetsPath, "deferred"))
    -- struct Global in deferred.wgsl: one f32, padded to 16 bytes as tint reads uniforms in whole vec4s
    main.pGlobalUniformBuffer = tkn.tknCreateUniformBufferPtr(pTknGfx, 16)
    -- Bind group layouts are reflected from the shader
    main.pLightingBindGroupLayout = tkn.tknCreateBindGroupLayoutPtr(pTknGfx, {main.pShader}, 0)
    main.pLightingBindGroup = tkn.tknCreateBindGroupPtr(pTknGfx, main.pLightingBindGroupLayout, {{
        binding = 0,
        pResource = main.pGlobalUniformBuffer,
    }, {
        binding = 1,
        pResource = main.pAlbedoAttachment,
    }, {
        binding = 2,
        pResource = main.pNormalAttachment,
    }})

    main.pGeometryPipeline = tkn.tknCreatePipelinePtr(pTknGfx, {
        pShader = main.pShader,
        vertexEntryPoint = "vsGeometry",
        fragmentEntryPoint = "fsGeometry",
        vertexBufferLayout = geometryVertexBufferLayout,
        instanceBufferLayout = geometryInstanceBufferLayout,
        colorAttachmentPtrs = {main.pAlbedoAttachment, main.pNormalAttachment},
        cullMode = tkn.TKN_CULL_MODE_NONE,
    })
    main.pLightingPipeline = tkn.tknCreatePipelinePtr(pTknGfx, {
        pShader = main.pShader,
        vertexEntryPoint = "vsLighting",
        fragmentEntryPoint = "fsLighting",
        bindGroupLayoutPtrs = {main.pLightingBindGroupLayout},
        colorAttachmentPtrs = {main.pSwapchainAttachment},
        cullMode = tkn.TKN_CULL_MODE_NONE,
    })
end

function main.update(pTknGfx, time)
    tkn.tknUpdateUniformBufferPtr(pTknGfx, main.pGlobalUniformBuffer, string.pack("<f", time)) -- Global: time
    tkn.tknUpdateInstancePtr(pTknGfx, main.pTriangleInstance, packGeometryInstances(time))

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
    })
    tkn.tknSetPipelinePtr(pTknGfx, main.pGeometryPipeline)
    tkn.tknDrawMeshPtr(pTknGfx, main.pTriangleMesh, main.pTriangleInstance)
    tkn.tknEndRenderPassPtr(pTknGfx)

    tkn.tknBeginRenderPassPtr(pTknGfx, {
        colorAttachments = {{
            pAttachment = main.pSwapchainAttachment,
            loadOp = tkn.TKN_LOAD_OP_CLEAR,
            storeOp = tkn.TKN_STORE_OP_STORE,
            clearColor = {0, 0, 0, 1},
        }},
    })
    tkn.tknSetPipelinePtr(pTknGfx, main.pLightingPipeline)
    tkn.tknSetBindGroupPtr(pTknGfx, 0, main.pLightingBindGroup)
    tkn.tknDrawPtr(pTknGfx, 3) -- Fullscreen triangle
    tkn.tknEndRenderPassPtr(pTknGfx)
end

function main.stop(pTknGfx)
    tkn.tknDestroyPipelinePtr(pTknGfx, main.pLightingPipeline)
    tkn.tknDestroyPipelinePtr(pTknGfx, main.pGeometryPipeline)
    tkn.tknDestroyBindGroupPtr(pTknGfx, main.pLightingBindGroup)
    tkn.tknDestroyBindGroupLayoutPtr(pTknGfx, main.pLightingBindGroupLayout)
    tkn.tknDestroyShaderPtr(pTknGfx, main.pShader)
    tkn.tknDestroyInstancePtr(pTknGfx, main.pTriangleInstance)
    tkn.tknDestroyMeshPtr(pTknGfx, main.pTriangleMesh)
    tkn.tknDestroyUniformBufferPtr(pTknGfx, main.pGlobalUniformBuffer)
    tkn.tknDestroyAttachmentPtr(pTknGfx, main.pNormalAttachment)
    tkn.tknDestroyAttachmentPtr(pTknGfx, main.pAlbedoAttachment)
end

return main
