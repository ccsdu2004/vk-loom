#version 450

layout(location = 0) in vec3 in_position;
layout(location = 1) in vec3 in_normal;
layout(location = 2) in vec2 in_uv;
layout(location = 3) in vec4 in_tangent;

layout(set = 0, binding = 1) uniform Transform {
    mat4 world;
} transform;

layout(set = 0, binding = 2) uniform Camera {
    mat4 view_projection;
} camera;

layout(location = 0) out vec3 v_normal;
layout(location = 1) out vec3 v_tangent;
layout(location = 2) out vec3 v_bitangent;
layout(location = 3) out vec2 v_uv;
layout(location = 4) out vec3 v_world_position;

void main() {
    const mat3 normal_matrix = mat3(transform.world);
    const vec4 world_position =
        transform.world * vec4(in_position, 1.0);
    gl_Position = camera.view_projection * world_position;
    v_normal = normalize(normal_matrix * in_normal);
    v_tangent = normalize(normal_matrix * in_tangent.xyz);
    v_bitangent = cross(v_normal, v_tangent) * in_tangent.w;
    v_uv = in_uv;
    v_world_position = world_position.xyz;
}
