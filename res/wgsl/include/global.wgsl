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
