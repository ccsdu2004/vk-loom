#version 450

// Simplified metallic/roughness PBR with a single directional light. The view
// direction assumes the camera sits at the world origin, which is the common
// prototype setup (an orbiting camera framing an object near the origin).
// prototypes that need exact specular can fall back to the explicit pipeline.

layout(location = 0) in vec3 v_normal;
layout(location = 1) in vec2 v_uv;
layout(location = 2) in vec3 v_world_position;

layout(set = 0, binding = 0) uniform sampler2D albedo;
layout(set = 0, binding = 3) uniform MaterialParams {
    vec4 params;  // x = metallic, y = roughness
} material;

layout(location = 0) out vec4 out_color;

const float PI = 3.14159265359;

float distribution_ggx(vec3 normal, vec3 half_vector, float roughness) {
    float a = roughness * roughness;
    float a2 = a * a;
    float n_dot_h = max(dot(normal, half_vector), 0.0);
    float d = (n_dot_h * n_dot_h * (a2 - 1.0) + 1.0);
    return a2 / (PI * d * d + 1e-6);
}

float geometry_schlick(float n_dot_v, float roughness) {
    float r = roughness + 1.0;
    float k = (r * r) / 8.0;
    return n_dot_v / (n_dot_v * (1.0 - k) + k);
}

vec3 fresnel_schlick(float cos_theta, vec3 f0) {
    return f0 + (1.0 - f0) * pow(clamp(1.0 - cos_theta, 0.0, 1.0), 5.0);
}

void main() {
    const vec3 normal = normalize(v_normal);
    const vec3 view = normalize(-v_world_position);
    const vec3 light = normalize(vec3(0.4, 0.8, 1.0));
    const vec3 half_vector = normalize(view + light);

    const vec3 base_color = texture(albedo, v_uv).rgb;
    const float metallic = clamp(material.params.x, 0.0, 1.0);
    const float roughness = clamp(material.params.y, 0.04, 1.0);

    const vec3 f0 = mix(vec3(0.04), base_color, metallic);
    const float n_dot_l = max(dot(normal, light), 0.0);
    const float n_dot_v = max(dot(normal, view), 0.0);

    const float d = distribution_ggx(normal, half_vector, roughness);
    const float g = geometry_schlick(n_dot_v, roughness) *
                    geometry_schlick(n_dot_l, roughness);
    const vec3 f = fresnel_schlick(max(dot(half_vector, view), 0.0), f0);

    const vec3 specular = (d * g * f) / (4.0 * n_dot_v * n_dot_l + 1e-4);
    const vec3 kd = (vec3(1.0) - f) * (1.0 - metallic);
    const vec3 diffuse = kd * base_color / PI;

    vec3 color = (diffuse + specular) * n_dot_l;
    color = color / (color + vec3(1.0));
    out_color = vec4(pow(color, vec3(1.0 / 2.2)), 1.0);
}
