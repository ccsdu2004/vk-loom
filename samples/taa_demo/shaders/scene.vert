#version 450

layout(location = 0) in vec3 in_position;
layout(location = 1) in vec3 in_normal;

layout(set = 0, binding = 1) uniform Transform {
    mat4 world;
} transform;

layout(set = 0, binding = 2) uniform Camera {
    mat4 view_projection;
} camera;

layout(set = 0, binding = 3) uniform Jitter {
    vec4 jitter;  // xy = NDC offset
} jitter_data;

layout(location = 0) out vec3 v_normal;

void main() {
    vec4 clip = camera.view_projection * transform.world *
                vec4(in_position, 1.0);
    clip.xy += jitter_data.jitter.xy * clip.w;
    gl_Position = clip;
    v_normal = mat3(transform.world) * in_normal;
}
