#version 450

layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec4 v_color;
layout(location = 0) out vec4 out_color;

layout(set = 0, binding = 0) uniform sampler2D glyphs;

void main() {
    // FreeType SDF encodes the signed distance as value - 128.
    const float distance = texture(glyphs, v_uv).r * 255.0 - 128.0;
    const float smoothing = max(fwidth(distance), 0.75);

    const float fill = smoothstep(-smoothing, smoothing, distance);
    const float outline = smoothstep(-smoothing, smoothing, distance + 10.0);

    const vec3 outline_color = vec3(0.02, 0.03, 0.06);
    const vec3 color = mix(outline_color, v_color.rgb, fill);
    const float alpha = max(fill, outline * 0.9) * v_color.a;
    out_color = vec4(color, alpha);
}
