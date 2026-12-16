// ───────────── Geometry pass: writes the G-buffer ─────────────
struct GeometryVertex { // A mesh vertex, laid out by geometryVertexBufferLayout in main.lua
    @location(0) position: vec3f,
    @location(1) normal: vec3f,
    @location(2) albedo: vec3f,
}

struct GeometryInstance { // An instance, laid out by geometryInstanceBufferLayout in main.lua
    @location(3) offset: vec3f,
    @location(4) scale: f32,
}

struct GeometryVaryings {
    @builtin(position) position: vec4f,
    @location(0) normal: vec3f,
    @location(1) albedo: vec3f,
}

struct GBuffer {
    @location(0) albedo: vec4f,
    @location(1) normal: vec4f,
}

@vertex
fn vsGeometry(vertex: GeometryVertex, instance: GeometryInstance) -> GeometryVaryings {
    return GeometryVaryings(vec4f(vertex.position * instance.scale + instance.offset, 1.0), vertex.normal, vertex.albedo);
}

@fragment
fn fsGeometry(input: GeometryVaryings) -> GBuffer {
    return GBuffer(vec4f(input.albedo, 1.0), vec4f(normalize(input.normal), 0.0));
}

// ───────────── Lighting pass: reads the G-buffer at its own pixel ─────────────
struct Global { // Must match the data given to tknUpdateUniformBufferPtr in main.lua
    time: f32,
}
@group(0) @binding(0) var<uniform> global: Global;
@group(0) @binding(1) var albedoTexture: texture_2d<f32>;
@group(0) @binding(2) var normalTexture: texture_2d<f32>;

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
