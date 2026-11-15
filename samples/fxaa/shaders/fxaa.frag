#version 450

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;

layout(set = 0, binding = 0) uniform sampler2D source_color;

float luma(vec3 color) {
    return dot(color, vec3(0.299, 0.587, 0.114));
}

void main() {
    vec2 uv = vec2(v_uv.x, 1.0 - v_uv.y);
    vec2 texel = 1.0 / vec2(textureSize(source_color, 0));

    vec3 rgbM = texture(source_color, uv).rgb;
    vec3 rgbNW = texture(source_color, uv + vec2(-1.0, -1.0) * texel).rgb;
    vec3 rgbNE = texture(source_color, uv + vec2( 1.0, -1.0) * texel).rgb;
    vec3 rgbSW = texture(source_color, uv + vec2(-1.0,  1.0) * texel).rgb;
    vec3 rgbSE = texture(source_color, uv + vec2( 1.0,  1.0) * texel).rgb;

    float lumaM = luma(rgbM);
    float lumaNW = luma(rgbNW);
    float lumaNE = luma(rgbNE);
    float lumaSW = luma(rgbSW);
    float lumaSE = luma(rgbSE);

    float lumaMin = min(lumaM, min(min(lumaNW, lumaNE),
                                   min(lumaSW, lumaSE)));
    float lumaMax = max(lumaM, max(max(lumaNW, lumaNE),
                                   max(lumaSW, lumaSE)));

    if (lumaMax - lumaMin < max(0.0312, lumaMax * 0.125)) {
        out_color = vec4(rgbM, 1.0);
        return;
    }

    vec2 dir;
    dir.x = -((lumaNW + lumaNE) - (lumaSW + lumaSE));
    dir.y =  ((lumaNW + lumaSW) - (lumaNE + lumaSE));
    float dir_reduce = max(
        (lumaNW + lumaNE + lumaSW + lumaSE) * (0.25 / 8.0), 1.0 / 128.0);
    float rcp_dir_min = 1.0 / (min(abs(dir.x), abs(dir.y)) + dir_reduce);
    dir = clamp(dir * rcp_dir_min, vec2(-8.0), vec2(8.0)) * texel;

    vec3 rgbA = 0.5 * (
        texture(source_color, uv + dir * (1.0 / 3.0 - 0.5)).rgb +
        texture(source_color, uv + dir * (2.0 / 3.0 - 0.5)).rgb);
    vec3 rgbB = rgbA * 0.5 + 0.25 * (
        texture(source_color, uv + dir * -0.5).rgb +
        texture(source_color, uv + dir *  0.5).rgb);

    float lumaB = luma(rgbB);
    vec3 result = (lumaB < lumaMin || lumaB > lumaMax) ? rgbA : rgbB;
    out_color = vec4(result, 1.0);
}
