-- tkn, as Tickernel main's tkn.lua: the functions of lua/src/tknLuaBinding.c, the enum values of tknConstants.lua, and
-- helpers on them.
require("tknConstants")
local tkn = _G.tkn

-- The bind groups by how often they change, as declared by res/wgsl/include/global.wgsl. Every pipeline's layout is
-- {global, pass, pipeline}: a group it leaves unused has the empty layout, and the empty bind group is set there.
tkn.GLOBAL_GROUP = 0
tkn.PASS_GROUP = 1
tkn.PIPELINE_GROUP = 2

-- The shader `name`, from the code in the format the platform runs, compiled from wgslShaders/name.wgsl
function tkn.tknCreateShaderPtrWithName(pTknGfx, assetsPath, name)
    local format = tkn.tknGetShaderFormat()
    local path = assetsPath .. "/" .. format .. "Shaders/" .. name .. "." .. format
    local file = assert(io.open(path, "rb"))
    local code = file:read("a")
    file:close()
    return tkn.tknCreateShaderPtr(pTknGfx, code)
end

return tkn
