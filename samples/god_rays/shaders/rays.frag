#version 450

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;

layout(set = 0, binding = 0) uniform sampler2D scene_color;

layout(set = 0, binding = 1) uniform Params {
    vec4 params;  // sun_uv.x, sun_uv.y, intensity, threshold
} params;

float luma(vec3 color) {
    return dot(color, vec3(0.299, 0.587, 0.114));
}

void main() {
    vec2 uv = vec2(v_uv.x, 1.0 - v_uv.y);
    vec3 scene = texture(scene_color, uv).rgb;
    vec2 sun_uv = params.params.xy;
    float intensity = params.params.z;
    float threshold = params.params.w;

    const int kSteps = 32;
    vec2 delta = (sun_uv - uv) / float(kSteps);
    vec3 rays = vec3(0.0);
    for (int i = 0; i < kSteps; ++i) {
        vec2 sample_uv = uv + delta * (float(i) + 1.0);
        vec3 sample_color = texture(scene_color, sample_uv).rgb;
        float brightness = max(luma(sample_color) - threshold, 0.0);
        float falloff = 1.0 - float(i) / float(kSteps);
        rays += sample_color * brightness * falloff;
    }
    rays /= float(kSteps);

    vec2 aspect = vec2(1.0, 1.0);
    float sun = smoothstep(0.10, 0.0, length((uv - sun_uv) * aspect));
    vec3 color = scene + (rays * 2.8 +
                          vec3(1.0, 0.82, 0.55) * sun * 0.9) * intensity;
    color = color / (color + vec3(1.0));
    out_color = vec4(color, 1.0);
}
