#version 450

layout(location = 0) in vec3 v_normal;
layout(location = 1) in vec3 v_world_position;
layout(location = 0) out vec4 out_color;

layout(set = 0, binding = 0) uniform sampler2D shadow_map;
layout(set = 0, binding = 3) uniform Light {
    mat4 view_projection;
} light;
layout(set = 0, binding = 4) uniform Tint {
    vec4 color;
} tint;

void main() {
    const vec3 normal = normalize(v_normal);
    const vec3 light_direction = normalize(vec3(-0.6, -1.0, -0.6));
    const float diffuse = max(dot(normal, -light_direction), 0.0);
    const vec3 view_direction =
        normalize(vec3(0.0, 3.4, 9.0) - v_world_position);
    const vec3 half_vector = normalize(-light_direction + view_direction);
    const float specular = pow(max(dot(normal, half_vector), 0.0), 32.0);

    const vec4 light_position =
        light.view_projection * vec4(v_world_position, 1.0);
    const vec3 projected = light_position.xyz / light_position.w;
    const vec2 uv = projected.xy * 0.5 + 0.5;

    float shadow = 1.0;
    if (uv.x >= 0.0 && uv.x <= 1.0 && uv.y >= 0.0 && uv.y <= 1.0) {
        const vec2 texel = 1.0 / vec2(textureSize(shadow_map, 0));
        const float bias = max(0.0025 * (1.0 - diffuse), 0.0008);
        float visible = 0.0;
        for (int y = -1; y <= 1; ++y) {
            for (int x = -1; x <= 1; ++x) {
                const float depth =
                    texture(shadow_map, uv + vec2(x, y) * texel).r;
                visible += projected.z - bias <= depth ? 1.0 : 0.0;
            }
        }
        shadow = visible / 9.0;
    }

    const vec3 ambient = 0.18 * tint.color.rgb;
    const vec3 color = ambient +
                       tint.color.rgb * diffuse * shadow +
                       vec3(0.35) * specular * shadow;
    out_color = vec4(color, tint.color.a);
}
