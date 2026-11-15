#version 450

layout(location = 0) in vec2 frag_uv;
layout(location = 1) in vec4 frag_color;

layout(location = 0) out vec4 out_color;

void main() {
    vec2 p = frag_uv * 2.0 - 1.0;
    float radius = length(p);
    if (radius > 1.0) {
        discard;
    }
    float alpha = smoothstep(1.0, 0.78, radius);
    vec3 glow = frag_color.rgb * (0.55 + 0.45 * (1.0 - radius));
    out_color = vec4(glow, frag_color.a * alpha);
}
