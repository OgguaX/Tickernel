// ───────────── Lighting pass: reads the G-buffer at its own pixel ─────────────
#include "lightingPass.wgsl"

@vertex
fn vsLighting(@builtin(vertex_index) vertexIndex: u32) -> @builtin(position) vec4f {
    let corner = vec2f(f32((vertexIndex << 1u) & 2u), f32(vertexIndex & 2u)); // (0,0) (2,0) (0,2)
    return vec4f(corner * 2.0 - 1.0, 0.0, 1.0);
}

@fragment
fn fsLighting(@builtin(position) position: vec4f) -> @location(0) vec4f {
    let pixel = vec2i(position.xy);
    let albedo = textureLoad(albedoTexture, pixel, 0);
    if (albedo.a == 0.0) {
        return vec4f(0.15, 0.28, 0.20, 1.0);
    }
    let normal = textureLoad(normalTexture, pixel, 0).xyz;
    let lightDirection = normalize(vec3f(cos(global.time), sin(global.time), 0.6));
    let diffuse = max(dot(normal, lightDirection), 0.0);
    return vec4f(albedo.rgb * (0.1 + 0.9 * diffuse), 1.0);
}
