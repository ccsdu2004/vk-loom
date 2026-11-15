#version 450

layout(location = 0) in vec3 frag_world;
layout(location = 1) in vec2 frag_uv;

layout(set = 0, binding = 0) uniform sampler2D reflection_texture;
layout(set = 0, binding = 7) uniform sampler2D ground_texture;

layout(set = 0, binding = 2) uniform Camera {
    mat4 view_projection;
} camera;

layout(location = 0) out vec4 out_color;

void main() {
    vec4 clip = camera.view_projection * vec4(frag_world, 1.0);
    vec2 screen_uv = clip.xy / clip.w * 0.5 + 0.5;
    vec3 reflected = texture(reflection_texture, screen_uv).rgb;
    float fade = smoothstep(12.0, 2.0, length(frag_world.xz));
    vec3 base = texture(ground_texture, frag_uv * 8.0).rgb * 0.16;
    vec3 color = mix(base, reflected, 0.72 * fade + 0.12);
    out_color = vec4(color, 1.0);
}
