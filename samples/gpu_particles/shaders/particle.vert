#version 450

layout(location = 0) in vec3 in_position;
layout(location = 1) in vec2 in_uv;

struct Particle {
    vec4 position_life;
    vec4 color;
};

layout(std430, binding = 0) readonly buffer Particles {
    Particle particles[];
} particle_data;

layout(set = 0, binding = 2) uniform CameraBasis {
    mat4 view_projection;
    vec4 right;
    vec4 up;
} camera;

layout(location = 0) out vec2 frag_uv;
layout(location = 1) out vec4 frag_color;

void main() {
    Particle particle = particle_data.particles[gl_InstanceIndex];
    float size = 0.04 + 0.08 * particle.position_life.w;
    vec3 world = particle.position_life.xyz +
                 camera.right.xyz * in_position.x * size +
                 camera.up.xyz * in_position.z * size;
    gl_Position = camera.view_projection * vec4(world, 1.0);
    frag_uv = in_uv;
    frag_color = particle.color;
}
