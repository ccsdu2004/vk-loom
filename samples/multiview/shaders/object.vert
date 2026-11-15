#version 450
#extension GL_ARB_shader_viewport_layer_array : require

layout(location = 0) in vec3 in_position;
layout(location = 1) in vec3 in_normal;
layout(location = 2) in vec2 in_uv;

layout(set = 0, binding = 1) uniform Transform {
    mat4 model;
} transform;

layout(set = 0, binding = 2) uniform ViewProjections {
    mat4 matrices[3];
} cameras;

layout(location = 0) out vec3 frag_normal;
layout(location = 1) out vec2 frag_uv;

void main() {
    gl_ViewportIndex = gl_InstanceIndex;
    vec4 world = transform.model * vec4(in_position, 1.0);
    frag_normal = mat3(transform.model) * in_normal;
    frag_uv = in_uv;
    gl_Position = cameras.matrices[gl_InstanceIndex] * world;
}
