#version 450

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;

void main() {
    float t = clamp(v_uv.y, 0.0, 1.0);
    vec3 top = vec3(0.006, 0.010, 0.026);
    vec3 mid = vec3(0.018, 0.040, 0.070);
    vec3 horizon = vec3(0.060, 0.095, 0.150);
    vec3 color = mix(horizon, mid, smoothstep(0.15, 0.55, t));
    color = mix(color, top, smoothstep(0.55, 1.0, t));
    out_color = vec4(color, 1.0);
}
