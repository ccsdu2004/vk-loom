#version 450

layout(location = 0) in vec3 frag_normal;
layout(location = 1) in vec2 frag_uv;
layout(location = 2) in vec3 frag_world;

layout(std430, binding = 0) readonly buffer Lights {
    vec4 data[];
} lights;

layout(std430, binding = 1) readonly buffer TileIndices {
    uint indices[];
} tile_indices;

layout(std430, binding = 2) readonly buffer TileCounts {
    uint counts[];
} tile_counts;

layout(set = 0, binding = 5) uniform CameraPosition {
    vec4 position;
} camera_position;

layout(set = 0, binding = 6) uniform TileInfo {
    vec4 info;  // tile_size, tiles_x, 0, max_lights
} tile_info;

layout(set = 0, binding = 7) uniform sampler2D albedo_texture;

layout(set = 0, binding = 8) uniform Tint {
    vec4 color;
} tint;

layout(location = 0) out vec4 out_color;

void main() {
    ivec2 tile = ivec2(gl_FragCoord.xy / tile_info.info.x);
    uint tiles_x = uint(tile_info.info.y);
    uint max_lights = uint(tile_info.info.w);
    uint tile_index = uint(tile.y) * tiles_x + uint(tile.x);
    uint count = min(tile_counts.counts[tile_index], max_lights);

    vec3 n = normalize(frag_normal);
    vec3 albedo = texture(albedo_texture, frag_uv * 3.0).rgb *
                  tint.color.rgb;
    vec3 view_dir = normalize(camera_position.position.xyz - frag_world);
    vec3 color = albedo * 0.12;

    for (uint i = 0; i < count; ++i) {
        uint light_index = tile_indices.indices[tile_index * max_lights + i];
        vec3 to_light = lights.data[light_index * 2].xyz - frag_world;
        float distance = length(to_light);
        vec3 light_dir = to_light / max(distance, 1e-4);
        float attenuation = 1.0 / (1.0 + 0.15 * distance +
                                   0.08 * distance * distance);
        float diffuse = max(dot(n, light_dir), 0.0);
        vec3 half_dir = normalize(light_dir + view_dir);
        float specular = pow(max(dot(n, half_dir), 0.0), 48.0);
        color += (albedo * diffuse + vec3(0.25) * specular) *
                 lights.data[light_index * 2 + 1].rgb * attenuation;
    }

    color = color / (color + vec3(1.0));
    out_color = vec4(color, 1.0);
}
