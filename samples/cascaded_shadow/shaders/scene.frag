#version 450

layout(location = 0) in vec3 frag_normal;
layout(location = 1) in vec3 frag_world;

layout(set = 0, binding = 0) uniform sampler2D shadow_cascade0;
layout(set = 0, binding = 7) uniform sampler2D shadow_cascade1;
layout(set = 0, binding = 8) uniform sampler2D shadow_cascade2;

layout(set = 0, binding = 3) uniform Cascades {
    mat4 light_view_projection[3];
} cascades;

layout(set = 0, binding = 4) uniform CascadeSplits {
    vec4 splits;  // near, split1, split2, far
} cascade_splits;

layout(set = 0, binding = 5) uniform CameraPosition {
    vec4 position;
} camera_position;

layout(set = 0, binding = 6) uniform Tint {
    vec4 color;
} tint;

layout(location = 0) out vec4 out_color;

const vec3 kLightDirection = normalize(vec3(-0.55, -1.0, -0.35));
const float kShadowTexel = 1.0 / 1024.0;
const float kShadowBias = 0.0018;

float sample_shadow(int cascade, vec2 uv, float depth) {
    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) {
        return 1.0;
    }
    float sum = 0.0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            vec2 offset = vec2(float(x), float(y)) * kShadowTexel;
            float stored = 0.0;
            if (cascade == 0) {
                stored = texture(shadow_cascade0, uv + offset).r;
            } else if (cascade == 1) {
                stored = texture(shadow_cascade1, uv + offset).r;
            } else {
                stored = texture(shadow_cascade2, uv + offset).r;
            }
            sum += depth - kShadowBias <= stored ? 1.0 : 0.0;
        }
    }
    return sum / 9.0;
}

void main() {
    vec3 n = normalize(frag_normal);
    vec3 albedo = tint.color.rgb;
    float distance_to_camera =
        length(frag_world - camera_position.position.xyz);

    int cascade = 0;
    if (distance_to_camera >= cascade_splits.splits.y) {
        cascade = 1;
    }
    if (distance_to_camera >= cascade_splits.splits.z) {
        cascade = 2;
    }

    vec4 shadow_pos = cascades.light_view_projection[cascade] *
                      vec4(frag_world, 1.0);
    vec2 shadow_uv = shadow_pos.xy * 0.5 + 0.5;
    float shadow = sample_shadow(cascade, shadow_uv, shadow_pos.z);

    float diffuse = max(dot(n, -kLightDirection), 0.0);
    vec3 color = albedo * (diffuse * shadow * 0.92 + 0.12);
    color = color / (color + vec3(1.0));
    out_color = vec4(color, 1.0);
}
