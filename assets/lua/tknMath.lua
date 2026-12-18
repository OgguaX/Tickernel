-- Math, as Tickernel main's tknMath.lua. Matrices are column by column, as WGSL reads them.
local tknMath = {}

-- 0xRRGGBBAA to 0xAABBGGRR, the bytes R, G, B, A in memory as a little-endian u32: WGSL's unpack4x8unorm reads them so
function tknMath.rgbaToAbgr(rgba)
    local r = (rgba >> 24) & 0xFF
    local g = (rgba >> 16) & 0xFF
    local b = (rgba >> 8) & 0xFF
    local a = rgba & 0xFF
    return (a << 24) | (b << 16) | (g << 8) | r
end

function tknMath.cross(a, b)
    return {a[2] * b[3] - a[3] * b[2], a[3] * b[1] - a[1] * b[3], a[1] * b[2] - a[2] * b[1]}
end

function tknMath.normalize(v)
    local length = math.sqrt(v[1] * v[1] + v[2] * v[2] + v[3] * v[3])
    return {v[1] / length, v[2] / length, v[3] / length}
end

function tknMath.dot(a, b)
    return a[1] * b[1] + a[2] * b[2] + a[3] * b[3]
end

-- The view from eye to the origin, z up
function tknMath.lookAtOrigin(eye)
    local back = tknMath.normalize(eye)
    local right = tknMath.normalize(tknMath.cross({0, 0, 1}, back))
    local up = tknMath.cross(back, right)
    return {
        right[1], up[1], back[1], 0,
        right[2], up[2], back[2], 0,
        right[3], up[3], back[3], 0,
        -tknMath.dot(right, eye), -tknMath.dot(up, eye), -tknMath.dot(back, eye), 1,
    }
end

-- WebGPU's perspective projection, depth from 0 at near to 1 at far
function tknMath.perspective(fovY, aspect, near, far)
    local f = 1 / math.tan(fovY / 2)
    return {
        f / aspect, 0, 0, 0,
        0, f, 0, 0,
        0, 0, far / (near - far), -1,
        0, 0, near * far / (near - far), 0,
    }
end

return tknMath
