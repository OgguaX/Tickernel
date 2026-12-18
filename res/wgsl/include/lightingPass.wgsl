#include "global.wgsl"

// The pass group of the lighting pass: the G-buffer written by the geometry pass (voxel.wgsl), albedo with alpha 1 on a
// surface and 0 on the background, and the world normal
@group(PASS_GROUP) @binding(0) var albedoTexture: texture_2d<f32>;
@group(PASS_GROUP) @binding(1) var normalTexture: texture_2d<f32>;
