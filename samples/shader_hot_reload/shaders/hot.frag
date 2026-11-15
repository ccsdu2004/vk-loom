#version 450

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;

layout(set = 0, binding = 1) uniform Time {
    vec4 time;
} time_data;

void main() {
    vec2 uv = vec2(v_uv.x, 1.0 - v_uv.y);
    float wave = 0.5 + 0.5 * sin(uv.x * 14.0 +
                                 time_data.time.x * 2.0);
    vec3 color = vec3(0.18 + 0.55 * uv.x,
                      0.22 + 0.40 * uv.y,
                      0.55 + 0.35 * wave);
    color *= 0.55 + 0.45 * sin((uv.x + uv.y) * 10.0 +
                               time_data.time.x);
    out_color = vec4(color, 1.0);
}
