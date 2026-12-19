// ───────────── UI: images and text, as Tickernel main's ui.vert, image.frag and text.frag ─────────────
// Every node is a mesh of its own and one instance. The pipeline group holds the node's texture: an image's, or a font's
// atlas, whose red is the glyphs' coverage (ui/uiRenderPass.lua).
#include "global.wgsl"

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
