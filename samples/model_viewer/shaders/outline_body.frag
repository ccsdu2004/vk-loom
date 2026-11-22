#version 450

layout(location = 0) in vec3 v_normal;
layout(location = 1) in vec3 v_world_position;
layout(location = 0) out vec4 out_color;

void main() {
    const vec3 normal = normalize(v_normal);
    const vec3 light = normalize(vec3(0.4, 0.8, 1.0));
    const vec3 view = normalize(vec3(0.0, 0.0, 3.0) - v_world_position);
    const vec3 half_vector = normalize(light + view);

    const float diffuse = max(dot(normal, light), 0.0);
    const float specular = pow(max(dot(normal, half_vector), 0.0), 48.0);
    const vec3 base = vec3(0.72, 0.75, 0.82);
    out_color = vec4(base * (0.2 + 0.8 * diffuse) + vec3(0.3) * specular,
                     1.0);
}
