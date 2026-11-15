#version 450

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;

layout(set = 0, binding = 0) uniform sampler2D source_color;

layout(set = 0, binding = 1) uniform BlurDirection {
    vec2 texel;
} blur;

const float weights[5] = {0.227027, 0.1945946, 0.1216216,
                          0.054054, 0.016216};

void main() {
    vec2 uv = vec2(v_uv.x, 1.0 - v_uv.y);
    vec3 color = texture(source_color, uv).rgb * weights[0];
    for (int i = 1; i < 5; ++i) {
        vec2 offset = blur.texel * float(i);
        color += texture(source_color, uv + offset).rgb * weights[i];
        color += texture(source_color, uv - offset).rgb * weights[i];
    }
    out_color = vec4(color, 1.0);
}
