// Generated from res/wgsl/lighting.wgsl by res/wgsl/expandIncludes.cmake: edit that file
// ───────────── Lighting pass: reads the G-buffer at its own pixel ─────────────
// The bind groups by how often they change, as the descriptor sets of Tickernel main: every pipeline's layout is
// {global, pass, pipeline} (main.lua), a group that is not used being empty
const GLOBAL_GROUP = 0; // Once per frame, the same for every pass
const PASS_GROUP = 1; // Once per render pass
const PIPELINE_GROUP = 2; // Once per pipeline: its own resources, as a material's textures

struct Global { // Laid out by globalFields in main.lua
    view: mat4x4f, // World to view: the view looks down -z, the world is z-up
    projection: mat4x4f, // View to clip, depth from 0 at near to 1 at far
    time: f32, // Seconds since the start
}
@group(GLOBAL_GROUP) @binding(0) var<uniform> global: Global;


// The pass group of the lighting pass: the G-buffer written by the geometry pass (voxel.wgsl), albedo with alpha 1 on a
// surface and 0 on the background, and the world normal
@group(PASS_GROUP) @binding(0) var albedoTexture: texture_2d<f32>;
@group(PASS_GROUP) @binding(1) var normalTexture: texture_2d<f32>;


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
