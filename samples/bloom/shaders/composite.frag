#version 450

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;

layout(set = 0, binding = 0) uniform sampler2D scene_color;
layout(set = 0, binding = 7) uniform sampler2D bloom_texture;

void main() {
    vec2 uv = vec2(v_uv.x, 1.0 - v_uv.y);
    vec3 scene = texture(scene_color, uv).rgb;
    vec3 bloom = texture(bloom_texture, uv).rgb;
    vec3 color = scene + bloom * 0.85;
    color = color / (color + vec3(1.0));
    out_color = vec4(color, 1.0);
}
