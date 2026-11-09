#version 450

layout(location = 0) in vec3 in_position;
layout(location = 0) out vec3 v_position;

layout(set = 0, binding = 1) uniform Transform {
    mat4 world;
} transform;

void main() {
    v_position = in_position;
    gl_Position = transform.world * vec4(in_position, 1.0);
}
