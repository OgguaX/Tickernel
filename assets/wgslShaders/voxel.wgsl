// Generated from res/wgsl/voxel.wgsl by res/wgsl/expandIncludes.cmake: edit that file
// ───────────── Voxel geometry pass: writes the G-buffer ─────────────
// Each voxel is a point sprite: a square facing the camera, a voxel wide at its depth, as the points of Tickernel main
// (gl_PointSize). WebGPU's points are one pixel, so the square is an instanced quad: the mesh is its corners, the
// instances the voxels. The pass and pipeline groups are empty.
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


struct Voxel { // An instance, laid out by voxelInstanceFields in deferredRenderPass.lua
    @location(1) position: vec3f, // The voxel's center
    @location(2) color: u32, // RGBA8, red in the lowest byte
    @location(3) normalMask: u32, // Bit i set: neighbor i of the tvox order is empty. Bits 0 to 5: -x +x -y +y -z +z
}

struct VoxelVaryings {
    @builtin(position) position: vec4f,
    @location(0) @interpolate(flat) albedo: vec3f,
    @location(1) @interpolate(flat) normal: vec3f,
}

struct GBuffer {
    @location(0) albedo: vec4f,
    @location(1) normal: vec4f,
}

// Wider than a voxel, as a cube seen along a diagonal covers more than its face: no gap opens between neighbors
const spriteSize = 0.9;

@vertex
fn vsVoxel(@location(0) corner: vec2f, voxel: Voxel) -> VoxelVaryings {
    // The normal points out of the open faces; a voxel open on two opposite faces only faces up
    let negativeFaces = vec3f((vec3u(voxel.normalMask) >> vec3u(0u, 2u, 4u)) & vec3u(1u));
    let positiveFaces = vec3f((vec3u(voxel.normalMask) >> vec3u(1u, 3u, 5u)) & vec3u(1u));
    let normal = positiveFaces - negativeFaces;
    let viewPosition = global.view * vec4f(voxel.position, 1.0);
    return VoxelVaryings(
        global.projection * (viewPosition + vec4f(corner * spriteSize, 0.0, 0.0)),
        unpack4x8unorm(voxel.color).rgb,
        select(normalize(normal), vec3f(0.0, 0.0, 1.0), all(normal == vec3f(0.0))),
    );
}

@fragment
fn fsVoxel(input: VoxelVaryings) -> GBuffer {
    // Alpha 1 marks a surface for the lighting pass
    return GBuffer(vec4f(input.albedo, 1.0), vec4f(input.normal, 0.0));
}
