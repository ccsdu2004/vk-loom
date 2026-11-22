#version 450

layout(location = 0) in vec3 in_position;
layout(location = 1) in vec3 in_normal;

layout(set = 0, binding = 1) uniform Transform {
    mat4 world;
} transform;

layout(set = 0, binding = 2) uniform Light {
    mat4 view_projection;
} light;

void main() {
    gl_Position =
        light.view_projection * transform.world * vec4(in_position, 1.0);
    // Keep the normal input consumed by the shader so the vertex layout can
    // be shared with the lit scene pipeline.
    gl_Position.xyz += in_normal * 0.0;
}
