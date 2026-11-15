#version 450

layout(location = 0) in vec3 v_normal;
layout(location = 1) in vec3 v_tangent;
layout(location = 2) in vec3 v_bitangent;
layout(location = 3) in vec2 v_uv;
layout(location = 4) in vec3 v_world_position;
layout(location = 0) out vec4 out_color;

layout(set = 0, binding = 0) uniform sampler2D albedo;
layout(set = 0, binding = 6) uniform sampler2D normal_map;
layout(set = 0, binding = 3) uniform Tint {
    vec4 color;
} tint;
layout(set = 0, binding = 4) uniform Light {
    vec4 position;
} light;
layout(set = 0, binding = 5) uniform CameraPosition {
    vec4 position;
} camera;

void main() {
    const vec3 geometric_normal = normalize(v_normal);
    const vec3 tangent = normalize(v_tangent);
    const vec3 bitangent = normalize(v_bitangent);
    const vec3 sample_normal =
        texture(normal_map, v_uv).rgb * 2.0 - 1.0;
    const vec3 normal = normalize(
        tangent * sample_normal.x +
        bitangent * sample_normal.y +
        geometric_normal * sample_normal.z);

    const vec3 light_vector = light.position.xyz - v_world_position;
    const float distance = length(light_vector);
    const vec3 light_direction = light_vector / max(distance, 0.0001);
    const vec3 view = normalize(camera.position.xyz - v_world_position);
    const vec3 half_vector = normalize(light_direction + view);

    const float diffuse = max(dot(normal, light_direction), 0.0);
    const float specular =
        pow(max(dot(normal, half_vector), 0.0), 64.0);
    const float attenuation =
        1.0 / (1.0 + 0.12 * distance + 0.05 * distance * distance);
    const vec3 albedo_color = texture(albedo, v_uv).rgb * tint.color.rgb;

    const vec3 ambient = albedo_color * 0.18;
    const vec3 lit =
        albedo_color * diffuse * 2.4 +
        vec3(0.45) * specular;
    out_color = vec4(ambient + lit * attenuation, 1.0);
}
