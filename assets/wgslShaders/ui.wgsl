// Generated from res/wgsl/ui.wgsl by res/wgsl/expandIncludes.cmake: edit that file
// ───────────── UI: images and text, as Tickernel main's ui.vert, image.frag and text.frag ─────────────
// Every node is a mesh of its own and one instance. The pipeline group holds the node's texture: an image's, or a font's
// atlas, whose red is the glyphs' coverage (ui/uiRenderPass.lua).
// The bind groups by how often they change, as the descriptor sets of Tickernel main: every pipeline's layout is
// {global, pass, pipeline} (tkn.lua), a group that is not used being empty
const GLOBAL_GROUP = 0; // Once per frame, the same for every pass
const PASS_GROUP = 1; // Once per render pass
const PIPELINE_GROUP = 2; // Once per pipeline: its own resources, as a material's textures

struct Global { // Laid out by globalFields in main.lua
    view: mat4x4f, // World to view: the view looks down -z, the world is z-up
    projection: mat4x4f, // View to clip, depth from 0 at near to 1 at far
    time: f32, // Seconds since the start
}
@group(GLOBAL_GROUP) @binding(0) var<uniform> global: Global;


@group(PIPELINE_GROUP) @binding(0) var uiTexture: texture_2d<f32>;
@group(PIPELINE_GROUP) @binding(1) var uiSampler: sampler;

struct UiVaryings {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
    @location(1) color: vec4f,
    @location(2) alphaThreshold: f32,
}

// The fields of ui.vertexFields and ui.instanceFields (ui/ui.lua): model is the node's 3 x 3 transform, column by column
@vertex
fn vsUi(@location(0) position: vec2f, @location(1) uv: vec2f,
        @location(2) model0: vec3f, @location(3) model1: vec3f, @location(4) model2: vec3f,
        @location(5) color: u32, @location(6) alphaThreshold: f32) -> UiVaryings {
    let transformed = mat3x3f(model0, model1, model2) * vec3f(position, 1.0);
    // The UI's y goes down, as Vulkan's clip space in Tickernel main; WebGPU's goes up
    return UiVaryings(vec4f(transformed.x, -transformed.y, 0.0, 1.0), uv, unpack4x8unorm(color), alphaThreshold);
}

@fragment
fn fsImage(in: UiVaryings) -> @location(0) vec4f {
    let textureColor = textureSample(uiTexture, uiSampler, in.uv);
    if (textureColor.a < in.alphaThreshold) {
        discard;
    }
    return textureColor * in.color;
}

@fragment
fn fsText(in: UiVaryings) -> @location(0) vec4f {
    let coverage = textureSample(uiTexture, uiSampler, in.uv).r;
    if (coverage < in.alphaThreshold) {
        discard;
    }
    return vec4f(in.color.rgb, in.color.a * coverage);
}
