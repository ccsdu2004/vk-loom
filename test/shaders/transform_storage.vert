#version 450

layout(location = 0) in vec3 in_position;

layout(set = 0, binding = 3, std430) readonly buffer Transforms {
    mat4 transforms[];
} item_transforms;

void main() {
    gl_Position =
        item_transforms.transforms[gl_InstanceIndex] * vec4(in_position, 1.0);
}
