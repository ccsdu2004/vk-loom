#version 450

layout(location = 0) in vec3 v_normal;
layout(location = 1) in vec3 v_world_position;
layout(location = 0) out vec4 out_color;

layout(set = 0, binding = 3) uniform BaseColor {
    vec4 base_color_metallic;
} base;
layout(set = 0, binding = 4) uniform Roughness {
    vec4 params;
} material;
layout(set = 0, binding = 5) uniform CameraPosition {
    vec4 position;
} camera;

const float PI = 3.14159265359;
const vec3 LIGHT_DIRECTIONS[3] = vec3[3](
    normalize(vec3(0.5, 1.0, 0.4)),
    normalize(vec3(-0.6, 0.3, 0.8)),
    normalize(vec3(0.1, 0.4, -1.0)));
const vec3 LIGHT_COLORS[3] = vec3[3](
    vec3(1.0, 0.94, 0.84),
    vec3(0.3, 0.5, 1.0),
    vec3(1.0, 0.35, 0.6));
const float LIGHT_INTENSITIES[3] = float[3](3.2, 1.0, 1.6);

float distributionGGX(vec3 normal, vec3 half_vector, float roughness) {
    const float a = roughness * roughness;
    const float a2 = a * a;
    const float n_dot_h = max(dot(normal, half_vector), 0.0);
    const float d = n_dot_h * n_dot_h * (a2 - 1.0) + 1.0;
    return a2 / max(PI * d * d, 0.0001);
}

float geometrySchlickGGX(float n_dot_v, float roughness) {
    const float r = roughness + 1.0;
    const float k = (r * r) / 8.0;
    return n_dot_v / (n_dot_v * (1.0 - k) + k);
}

float geometrySmith(vec3 normal, vec3 view, vec3 light,
                    float roughness) {
    const float n_dot_v = max(dot(normal, view), 0.0);
    const float n_dot_l = max(dot(normal, light), 0.0);
    return geometrySchlickGGX(n_dot_v, roughness) *
           geometrySchlickGGX(n_dot_l, roughness);
}

vec3 fresnelSchlick(float cos_theta, vec3 f0) {
    return f0 + (1.0 - f0) * pow(clamp(1.0 - cos_theta, 0.0, 1.0), 5.0);
}

vec3 aces(vec3 color) {
    return clamp((color * (2.51 * color + 0.03)) /
                     (color * (2.43 * color + 0.59) + 0.14),
                 0.0, 1.0);
}

void main() {
    const vec3 normal = normalize(v_normal);
    const vec3 view = normalize(camera.position.xyz - v_world_position);
    const vec3 base_color = base.base_color_metallic.rgb;
    const float metallic = clamp(base.base_color_metallic.a, 0.0, 1.0);
    const float roughness =
        clamp(material.params.x, 0.045, 1.0);

    const vec3 f0 = mix(vec3(0.04), base_color, metallic);
    vec3 color = base_color * 0.03 * (1.0 - metallic);

    for (int index = 0; index < 3; ++index) {
        const vec3 light = normalize(LIGHT_DIRECTIONS[index]);
        const vec3 half_vector = normalize(view + light);
        const float n_dot_l = max(dot(normal, light), 0.0);
        if (n_dot_l <= 0.0) {
            continue;
        }

        const float ndf =
            distributionGGX(normal, half_vector, roughness);
        const float g = geometrySmith(normal, view, light, roughness);
        const vec3 f =
            fresnelSchlick(max(dot(half_vector, view), 0.0), f0);

        const vec3 numerator = ndf * g * f;
        const float denominator =
            4.0 * max(dot(normal, view), 0.0) * n_dot_l + 0.0001;
        const vec3 specular = numerator / denominator;
        const vec3 kd = (vec3(1.0) - f) * (1.0 - metallic);
        const vec3 radiance =
            LIGHT_COLORS[index] * LIGHT_INTENSITIES[index];

        color += (kd * base_color / PI + specular) * radiance * n_dot_l;
    }

    out_color = vec4(aces(color), 1.0);
}
