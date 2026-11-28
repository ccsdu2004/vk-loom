#version 450

layout(location = 0) in vec3 frag_normal;
layout(location = 1) in vec3 frag_world;

layout(std140, set = 0, binding = 1) uniform Showcase {
    mat4 model;
    mat4 view_projection;
    mat4 light_view_projection;
    vec4 base_color;
    vec4 light_position;
    vec4 light_direction;
    vec4 light_color;
    vec4 params;
} u;

layout(set = 0, binding = 0) uniform sampler2D shadow_map;

layout(location = 0) out vec4 out_color;

void main() {
    vec3 n = normalize(frag_normal);
    vec3 to_light = u.light_position.xyz - frag_world;
    float dist = length(to_light);
    vec3 l = to_light / max(dist, 0.001);
    float cos_angle = dot(-l, normalize(u.light_direction.xyz));
    float inner = u.params.x;
    float outer = u.params.y;
    float spot = smoothstep(outer, inner, cos_angle);
    float attenuation = 1.0 / (1.0 + dist * dist * 0.035);
    float diffuse = max(dot(n, l), 0.0);
    float rim = pow(1.0 - max(dot(n, -l), 0.0), 2.0);

    vec3 albedo = u.base_color.rgb;
    vec3 key = u.light_color.rgb * (diffuse * attenuation * spot *
                                    u.params.z);
    vec3 ambient = albedo * vec3(0.020, 0.026, 0.040) * u.params.w;
    vec4 light_clip = u.light_view_projection * vec4(frag_world, 1.0);
    vec3 shadow_coord = light_clip.xyz / light_clip.w;
    shadow_coord.xy = shadow_coord.xy * 0.5 + 0.5;
    float shadow = 0.0;
    if (shadow_coord.x > 0.0 && shadow_coord.x < 1.0 &&
        shadow_coord.y > 0.0 && shadow_coord.y < 1.0 &&
        shadow_coord.z > 0.0 && shadow_coord.z < 1.0) {
        vec2 texel = vec2(1.0 / 2048.0);
        for (int y = -1; y <= 1; ++y) {
            for (int x = -1; x <= 1; ++x) {
                float depth = texture(shadow_map,
                                      shadow_coord.xy + vec2(x, y) * texel).r;
                shadow += shadow_coord.z - 0.0030 > depth ? 0.0 : 1.0;
            }
        }
        shadow /= 9.0;
    } else {
        shadow = 1.0;
    }

    vec3 view_dir = normalize(vec3(5.2, 3.4, 7.2) - frag_world);
    vec3 half_dir = normalize(l + view_dir);
    float specular = pow(max(dot(n, half_dir), 0.0), 36.0) *
                     attenuation * spot * 0.85;
    vec3 color = (albedo * key * shadow) + ambient +
                 u.light_color.rgb * (rim * spot * 0.10 + specular);
    out_color = vec4(color, 1.0);
}
