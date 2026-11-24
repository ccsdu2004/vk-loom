#version 450

layout(location = 0) in vec2 frag_uv;
layout(location = 1) in vec4 frag_color;

layout(location = 0) out vec4 out_color;

void main() {
    const float radius = length(frag_uv * 2.0 - 1.0);
    if (radius > 1.0) {
        discard;
    }
    const float core = smoothstep(1.0, 0.0, radius);
    const float alpha = core * frag_color.a;
    out_color = vec4(frag_color.rgb * alpha, alpha);
}
