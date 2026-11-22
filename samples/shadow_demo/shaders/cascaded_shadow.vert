#version 450

layout(location = 0) in vec3 in_position;

layout(set = 0, binding = 1) uniform Transform {
    mat4 model;
} transform;

layout(set = 0, binding = 2) uniform Light {
    mat4 light_view_projection;
} light;

void main() {
    gl_Position = light.light_view_projection * transform.model *
                  vec4(in_position, 1.0);
}
