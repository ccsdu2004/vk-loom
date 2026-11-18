#version 450

layout(location = 0) in vec2 frag_uv;

layout(set = 0, binding = 0) uniform sampler2D g_albedo;
layout(set = 0, binding = 1) uniform sampler2D g_normal;
layout(set = 0, binding = 2) uniform sampler2D g_position;

layout(set = 0, binding = 3) uniform Camera {
    vec4 camera_position;
} camera;

layout(set = 0, binding = 4) uniform Light {
    vec4 position_radius;
} light;

layout(set = 0, binding = 5) uniform LightColor {
    vec4 color_intensity;
} light_color;

layout(location = 0) out vec4 out_color;

void main() {
    const vec4 normal_sample = texture(g_normal, frag_uv);
    if (normal_sample.a < 0.5) {
        out_color = vec4(0.03, 0.04, 0.06, 1.0);
        return;
    }

    const vec3 albedo = texture(g_albedo, frag_uv).rgb;
    const vec3 normal = normalize(normal_sample.xyz);
    const vec3 world = texture(g_position, frag_uv).xyz;
    const vec3 view = normalize(camera.camera_position.xyz - world);

    const vec3 sun_direction = normalize(vec3(0.45, 1.0, 0.3));
    const float diffuse = max(dot(normal, sun_direction), 0.0);
    const vec3 halfway = normalize(sun_direction + view);
    const float specular =
        pow(max(dot(normal, halfway), 0.0), 48.0) * 0.25;

    vec3 color = albedo * (0.12 + 0.72 * diffuse) + vec3(specular);

    const vec3 to_light = light.position_radius.xyz - world;
    const float distance_sq = max(dot(to_light, to_light), 1e-4);
    const float attenuation =
        1.0 / (1.0 + distance_sq / max(light.position_radius.w, 1e-3));
    const float point_diffuse =
        max(dot(normal, normalize(to_light)), 0.0);
    color += albedo * light_color.color_intensity.rgb *
             (light_color.color_intensity.w * point_diffuse * attenuation);

    color = color / (color + vec3(1.0));
    out_color = vec4(color, 1.0);
}
