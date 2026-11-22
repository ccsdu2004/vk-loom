#version 450

layout(location = 0) in vec3 in_position;
layout(location = 1) in vec3 in_normal;
layout(location = 2) in vec2 in_uv;
layout(location = 3) in vec4 in_tangent;

layout(set = 0, binding = 1) uniform Transform {
    mat4 model;
} transform;

layout(set = 0, binding = 2) uniform Camera {
    mat4 view_projection;
} camera;

layout(location = 0) out vec3 frag_normal;
layout(location = 1) out vec2 frag_uv;
layout(location = 2) out vec3 frag_world;
layout(location = 3) out vec4 frag_tangent;

void main() {
    vec4 world = transform.model * vec4(in_position, 1.0);
    frag_world = world.xyz;
    frag_normal = mat3(transform.model) * in_normal;
    frag_uv = in_uv;
    frag_tangent = vec4(mat3(transform.model) * in_tangent.xyz,
                        in_tangent.w);
    gl_Position = camera.view_projection * world;
}
