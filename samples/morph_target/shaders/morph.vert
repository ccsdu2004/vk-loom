#version 450

layout(location = 0) in vec3 in_position;
layout(location = 1) in vec3 in_normal;
layout(location = 2) in vec2 in_uv;

layout(set = 0, binding = 0) readonly buffer MorphTargets {
    vec4 data[];
} morph_targets;

layout(set = 0, binding = 1) uniform Transform {
    mat4 model;
} transform;

layout(set = 0, binding = 2) uniform Camera {
    mat4 view_projection;
} camera;

layout(set = 0, binding = 3) uniform MorphWeights {
    vec4 weights;
} morph_weights;

layout(set = 0, binding = 4) uniform MorphInfo {
    vec4 info;  // vertex_count, target_count, 0, 0
} morph_info;

layout(location = 0) out vec3 frag_normal;
layout(location = 1) out vec2 frag_uv;

void main() {
    uint vertex = uint(gl_VertexIndex);
    uint target_count = uint(morph_info.info.y);
    uint target_stride = uint(morph_info.info.x) * 2u;

    vec3 position = in_position;
    vec3 normal = in_normal;
    for (uint target = 0; target < target_count; ++target) {
        uint offset = target * target_stride + vertex * 2u;
        float weight = morph_weights.weights[target];
        position += morph_targets.data[offset].xyz * weight;
        normal += morph_targets.data[offset + 1u].xyz * weight;
    }

    vec4 world = transform.model * vec4(position, 1.0);
    frag_normal = mat3(transform.model) * normalize(normal);
    frag_uv = in_uv;
    gl_Position = camera.view_projection * world;
}
