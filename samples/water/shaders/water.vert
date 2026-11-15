#version 450

layout(location = 0) in vec3 in_position;

layout(set = 0, binding = 1) uniform Transform {
    mat4 model;
} transform;

layout(set = 0, binding = 2) uniform Camera {
    mat4 view_projection;
} camera;

layout(set = 0, binding = 3) uniform Time {
    vec4 time;
} time_data;

layout(location = 0) out vec3 frag_world;
layout(location = 1) out vec3 frag_normal;
layout(location = 2) out vec2 frag_uv;

void main() {
    vec3 world = (transform.model * vec4(in_position, 1.0)).xyz;
    float t = time_data.time.x;
    float h = 0.18 * sin(world.x * 1.10 + t * 1.30) +
              0.12 * cos(world.z * 1.40 + t * 1.10) +
              0.06 * sin((world.x + world.z) * 2.0 - t * 1.70);
    world.y += h;

    float dhdx = 0.18 * 1.10 * cos(world.x * 1.10 + t * 1.30) +
                 0.06 * 2.0 * cos((world.x + world.z) * 2.0 - t * 1.70);
    float dhdz = -0.12 * 1.40 * sin(world.z * 1.40 + t * 1.10) +
                 0.06 * 2.0 * cos((world.x + world.z) * 2.0 - t * 1.70);

    frag_world = world;
    frag_normal = normalize(vec3(-dhdx, 1.0, -dhdz));
    frag_uv = world.xz * 0.08;
    gl_Position = camera.view_projection * vec4(world, 1.0);
}
