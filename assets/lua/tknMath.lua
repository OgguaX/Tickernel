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

-- The product of two colors, channel by channel, 0xFF being 1
function tknMath.multiplyColors(c1, c2)
    local a1 = (c1 >> 24) & 0xFF
    local r1 = (c1 >> 16) & 0xFF
    local g1 = (c1 >> 8) & 0xFF
    local b1 = c1 & 0xFF
    local a2 = (c2 >> 24) & 0xFF
    local r2 = (c2 >> 16) & 0xFF
    local g2 = (c2 >> 8) & 0xFF
    local b2 = c2 & 0xFF
    local a = (a1 * a2) // 255
    local r = (r1 * r2) // 255
    local g = (g1 * g2) // 255
    local b = (b1 * b2) // 255
    return (a << 24) | (r << 16) | (g << 8) | b
end

-- As Tickernel main's, which the UI's transforms are made with: a * b of a and b read row by row
function tknMath.multiplyMatrix3x3(a, b)
    return {
        a[1] * b[1] + a[2] * b[4] + a[3] * b[7],
        a[1] * b[2] + a[2] * b[5] + a[3] * b[8],
        a[1] * b[3] + a[2] * b[6] + a[3] * b[9],
        a[4] * b[1] + a[5] * b[4] + a[6] * b[7],
        a[4] * b[2] + a[5] * b[5] + a[6] * b[8],
        a[4] * b[3] + a[5] * b[6] + a[6] * b[9],
        a[7] * b[1] + a[8] * b[4] + a[9] * b[7],
        a[7] * b[2] + a[8] * b[5] + a[9] * b[8],
        a[7] * b[3] + a[8] * b[6] + a[9] * b[9],
    }
end

function tknMath.clamp(v, min, max)
    if v < min then
        return min
    elseif v > max then
        return max
    else
        return v
    end
end

-- The view from eye to the origin, z up, into out
function tknMath.lookAtOrigin(eyeX, eyeY, eyeZ, out)
    local eyeLength = math.sqrt(eyeX * eyeX + eyeY * eyeY + eyeZ * eyeZ)
    local backX, backY, backZ = eyeX / eyeLength, eyeY / eyeLength, eyeZ / eyeLength
    -- z x back, normalized
    local rightLength = math.sqrt(backX * backX + backY * backY)
    local rightX, rightY = -backY / rightLength, backX / rightLength
    -- back x right
    local upX, upY, upZ = -backZ * rightY, backZ * rightX, backX * rightY - backY * rightX
    out[1], out[2], out[3], out[4] = rightX, upX, backX, 0
    out[5], out[6], out[7], out[8] = rightY, upY, backY, 0
    out[9], out[10], out[11], out[12] = 0, upZ, backZ, 0
    out[13] = -(rightX * eyeX + rightY * eyeY)
    out[14] = -(upX * eyeX + upY * eyeY + upZ * eyeZ)
    out[15] = -(backX * eyeX + backY * eyeY + backZ * eyeZ)
    out[16] = 1
end

-- WebGPU's perspective projection, depth from 0 at near to 1 at far, into out
function tknMath.perspective(fovY, aspect, near, far, out)
    local f = 1 / math.tan(fovY / 2)
    out[1], out[2], out[3], out[4] = f / aspect, 0, 0, 0
    out[5], out[6], out[7], out[8] = 0, f, 0, 0
    out[9], out[10], out[11], out[12] = 0, 0, far / (near - far), -1
    out[13], out[14], out[15], out[16] = 0, 0, near * far / (near - far), 0
end

return tknMath
