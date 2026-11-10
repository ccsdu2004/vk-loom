#version 450

layout(location = 0) in vec3 in_position;
layout(location = 1) in vec3 in_normal;

layout(set = 0, binding = 2) uniform Camera {
    mat4 view_projection;
} camera;

layout(set = 0, binding = 3, std430) readonly buffer Transforms {
    mat4 transforms[];
} item_transforms;

layout(location = 0) out vec3 v_normal;

void main() {
    const mat4 world = item_transforms.transforms[gl_InstanceIndex];
    gl_Position = camera.view_projection * world * vec4(in_position, 1.0);
    v_normal = mat3(world) * in_normal;
}
