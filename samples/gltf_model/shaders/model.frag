#version 450

layout(location = 0) in vec3 v_normal;
layout(location = 1) in vec3 v_world_position;
layout(location = 0) out vec4 out_color;

layout(push_constant) uniform PushConstants {
    vec4 light_position;
    vec4 light_color;
    vec4 camera_position;
    vec4 base_color;
} push;

void main() {
    const vec3 normal = normalize(v_normal);
    const vec3 light = normalize(push.light_position.xyz - v_world_position);
    const vec3 view = normalize(push.camera_position.xyz - v_world_position);
    const vec3 half_vector = normalize(light + view);

    const float diffuse = max(dot(normal, light), 0.0);
    const float specular = pow(max(dot(normal, half_vector), 0.0), 48.0);
    const float rim = pow(1.0 - max(dot(normal, view), 0.0), 2.5);

    const vec3 ambient = 0.16 * push.base_color.rgb;
    const vec3 color = ambient +
                       push.base_color.rgb * diffuse * push.light_color.rgb +
                       vec3(0.4) * specular * push.light_color.rgb +
                       vec3(0.12, 0.18, 0.24) * rim;
    out_color = vec4(color, push.base_color.a);
}
