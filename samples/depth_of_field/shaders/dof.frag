#version 450

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;

layout(set = 0, binding = 0) uniform sampler2D scene_color;
layout(set = 0, binding = 7) uniform sampler2D depth_texture;

layout(set = 0, binding = 1) uniform Params {
    vec4 params;  // near, far, focus_distance, aperture
} params;

float linear_depth(float depth) {
    float near_plane = params.params.x;
    float far_plane = params.params.y;
    return near_plane * far_plane /
           max(far_plane - depth * (far_plane - near_plane), 1e-4);
}

void main() {
    vec2 uv = vec2(v_uv.x, 1.0 - v_uv.y);
    vec3 center = texture(scene_color, uv).rgb;
    float center_depth = linear_depth(texture(depth_texture, uv).r);
    float focus = params.params.z;
    float coc = clamp(abs(center_depth - focus) /
                      max(focus, 0.001) * params.params.w, 0.0, 1.0);
    if (coc < 0.008) {
        out_color = vec4(center, 1.0);
        return;
    }

    vec3 sum = center;
    float total = 1.0;
    for (int i = 0; i < 16; ++i) {
        float angle = float(i) * 2.39996323;
        float radius = sqrt((float(i) + 0.5) / 16.0) * coc * 0.014;
        vec2 offset = vec2(cos(angle), sin(angle)) * radius;
        vec2 sample_uv = uv + offset;
        vec3 sample_color = texture(scene_color, sample_uv).rgb;
        float sample_depth = linear_depth(texture(depth_texture,
                                                  sample_uv).r);
        float sample_coc = clamp(abs(sample_depth - focus) /
                                 max(focus, 0.001) * params.params.w,
                                 0.0, 1.0);
        float weight = 1.0 - 0.5 * abs(sample_coc - coc);
        sum += sample_color * weight;
        total += weight;
    }
    out_color = vec4(sum / total, 1.0);
}
