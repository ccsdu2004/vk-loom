#version 450

layout(location = 0) in vec3 v_normal;
layout(location = 1) in vec3 v_world_position;
layout(location = 2) in vec2 v_uv;
layout(location = 0) out vec4 out_color;

layout(set = 0, binding = 3) uniform BaseColor {
    vec4 factor;
} base;
layout(set = 0, binding = 4) uniform sampler2D albedo;
layout(set = 0, binding = 5) uniform CameraPosition {
    vec4 position;
} camera;

const vec3 LIGHT_DIRECTIONS[3] = vec3[3](
    normalize(vec3(0.5, 1.0, 0.4)),
    normalize(vec3(-0.7, 0.3, 0.6)),
    normalize(vec3(0.2, 0.5, -1.0)));
const vec3 LIGHT_COLORS[3] = vec3[3](
    vec3(1.0, 0.94, 0.84),
    vec3(0.3, 0.55, 1.0),
    vec3(1.0, 0.45, 0.7));
const float LIGHT_INTENSITIES[3] = float[3](2.8, 1.1, 1.2);

void main() {
    vec3 normal = normalize(v_normal);
    if (!gl_FrontFacing) {
        normal = -normal;
    }
    const vec3 view = normalize(camera.position.xyz - v_world_position);
    const vec3 albedo_color = texture(albedo, v_uv).rgb * base.factor.rgb;

    vec3 color = albedo_color * 0.16;
    for (int index = 0; index < 3; ++index) {
        const vec3 light = LIGHT_DIRECTIONS[index];
        const vec3 half_vector = normalize(light + view);
        const float diffuse = max(dot(normal, light), 0.0);
        const float specular =
            pow(max(dot(normal, half_vector), 0.0), 48.0);
        const vec3 radiance =
            LIGHT_COLORS[index] * LIGHT_INTENSITIES[index];
        color += radiance * (albedo_color * diffuse + 0.28 * specular);
    }

    const float rim =
        pow(1.0 - max(dot(normal, view), 0.0), 2.0);
    color += vec3(0.08, 0.1, 0.14) * rim;
    out_color = vec4(color, base.factor.a);
}
