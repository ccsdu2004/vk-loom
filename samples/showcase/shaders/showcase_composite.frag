#version 450

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;

layout(set = 0, binding = 0) uniform sampler2D scene_color;
layout(set = 0, binding = 7) uniform sampler2D bloom_texture;

void main() {
    vec2 uv = vec2(v_uv.x, 1.0 - v_uv.y);
    vec3 scene = texture(scene_color, uv).rgb;
    vec3 bloom = texture(bloom_texture, uv).rgb;
    vec3 color = (scene + bloom * 0.55) * 1.15;
    const mat3 aces_in = mat3(
        0.59719, 0.07600, 0.02840,
        0.35458, 0.90834, 0.13383,
        0.04823, 0.01566, 0.83777);
    const mat3 aces_out = mat3(
         1.60475, -0.10208, -0.00327,
        -0.53108,  1.10813, -0.07276,
        -0.07367, -0.00605,  1.07602);
    color = aces_in * color;
    color = (color * (color + 0.0245786) - 0.000090537) /
            (color * (0.983729 * color + 0.4329510) + 0.238081);
    color = clamp(aces_out * color, 0.0, 1.0);
    color = pow(color, vec3(1.0 / 2.2));
    out_color = vec4(color, 1.0);
}
