// Generated from res/wgsl/overlay.wgsl by res/wgsl/expandIncludes.cmake: edit that file
// ───────────── Overlay: a textured quad blended over the frame ─────────────
// Its opacity is the color texture's alpha times the mask's red, as a UI image under a font's coverage. The pipeline
// group holds the textures and the sampler; the global and pass groups are the lighting pass's.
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


@group(PIPELINE_GROUP) @binding(0) var colorTexture: texture_2d<f32>; // RGBA8
@group(PIPELINE_GROUP) @binding(1) var maskTexture: texture_2d<f32>; // R8
@group(PIPELINE_GROUP) @binding(2) var overlaySampler: sampler;

struct OverlayVaryings {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
}

@vertex
fn vsOverlay(@builtin(vertex_index) vertexIndex: u32) -> OverlayVaryings {
    // Two triangles over the top left of the frame, uv from 0 at the quad's top left to 1 at its bottom right
    var corners = array(vec2f(0.0, 0.0), vec2f(1.0, 0.0), vec2f(1.0, 1.0), vec2f(0.0, 0.0), vec2f(1.0, 1.0), vec2f(0.0, 1.0));
    let uv = corners[vertexIndex];
    return OverlayVaryings(vec4f(-0.95 + 0.5 * uv.x, 0.95 - 0.5 * uv.y, 0.0, 1.0), uv);
}

@fragment
fn fsOverlay(in: OverlayVaryings) -> @location(0) vec4f {
    let color = textureSample(colorTexture, overlaySampler, in.uv);
    let mask = textureSample(maskTexture, overlaySampler, in.uv).r;
    return vec4f(color.rgb, color.a * mask);
}
