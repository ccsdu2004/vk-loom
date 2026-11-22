#version 450

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;

layout(set = 0, binding = 0) uniform sampler2D scene_color;
layout(set = 0, binding = 7) uniform sampler2D ao_texture;

void main() {
    vec2 uv = vec2(v_uv.x, 1.0 - v_uv.y);
    vec3 color = texture(scene_color, uv).rgb;
    float ao = texture(ao_texture, uv).r;
    color *= mix(0.55, 1.0, clamp(ao, 0.0, 1.0));
    color = color / (color + vec3(1.0));
    out_color = vec4(color, 1.0);
}
