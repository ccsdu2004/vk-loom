#version 450

// Luma edge detection (Sobel-style). Writes 1.0 on strong edges so the blend
// pass can apply directional smoothing.

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;

layout(set = 0, binding = 0) uniform sampler2D color_tex;

float luma(vec3 c) {
    return dot(c, vec3(0.299, 0.587, 0.114));
}

void main() {
    const vec2 ts = 1.0 / vec2(textureSize(color_tex, 0));
    const float left = luma(texture(color_tex, v_uv + vec2(-ts.x, 0.0)).rgb);
    const float right = luma(texture(color_tex, v_uv + vec2(ts.x, 0.0)).rgb);
    const float up = luma(texture(color_tex, v_uv + vec2(0.0, -ts.y)).rgb);
    const float down = luma(texture(color_tex, v_uv + vec2(0.0, ts.y)).rgb);

    const float gx = abs(right - left);
    const float gy = abs(down - up);
    const float edge = smoothstep(0.08, 0.18, max(gx, gy));
    out_color = vec4(edge, edge, edge, 1.0);
}
