#version 450

layout(location = 0) in vec3 in_position;
layout(location = 1) in vec3 in_normal;

layout(std140, set = 0, binding = 1) uniform Showcase {
    mat4 model;
    mat4 view_projection;
    mat4 light_view_projection;
    vec4 base_color;
    vec4 light_position;
    vec4 light_direction;
    vec4 light_color;
    vec4 params;
} u;

void main() {
    gl_Position = u.light_view_projection * u.model * vec4(in_position, 1.0);
}
