-- Voxel models, as Tickernel main's tknVoxel.lua
local tknMath = require("tknMath")
local voxelConfig = require("voxelConfig")
local tknVoxel = {}

-- The voxels of a .tvox (version 2, written by main's tknVoxel.lua) as Voxel instances of deferredRenderPass, centered
-- on the origin. A voxel with no open face is hidden by its neighbors and left out.
function tknVoxel.readTvoxInstances(path)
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
            -- The coordinates run from 1 to the size
            local position = instances.position
            position[#position + 1] = x - (sizeX + 1) / 2
            position[#position + 1] = y - (sizeY + 1) / 2
            position[#position + 1] = z - (sizeZ + 1) / 2
            instances.color[#instances.color + 1] = tknMath.rgbaToAbgr(voxelConfig[materialId].color)
            instances.normalMask[#instances.normalMask + 1] = normalMask
        end
    end
    return instances
end

return tknVoxel
