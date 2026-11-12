#version 450

layout(location = 0) in vec3 v_normal;
layout(location = 1) in vec3 v_world_position;
layout(location = 0) out vec4 out_color;

void main() {
    const vec3 normal = normalize(v_normal);
    const vec3 light = normalize(vec3(0.4, 0.8, 1.0));
    const float intensity = max(dot(normal, light), 0.0);

    float band = 0.2;
    if (intensity > 0.9) {
        band = 1.2;
    } else if (intensity > 0.7) {
        band = 1.0;
    } else if (intensity > 0.5) {
        band = 0.7;
    } else if (intensity > 0.3) {
        band = 0.45;
    }

    const vec3 base = vec3(0.92, 0.48, 0.22);
    out_color = vec4(base * band, 1.0);
}
