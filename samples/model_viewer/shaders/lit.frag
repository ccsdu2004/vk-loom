#version 450

// Adapted from vulkan-cpp-demo shader/model-light/gl.frag (zlib license);
// altered to use world-space lighting and Loom push constants.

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
    const float specular = pow(max(dot(normal, half_vector), 0.0), 64.0);

    const vec3 ambient = 0.18 * push.base_color.rgb;
    const vec3 color = ambient +
                       push.base_color.rgb * diffuse * push.light_color.rgb +
                       vec3(0.35) * specular * push.light_color.rgb;
    out_color = vec4(color, push.base_color.a);
}
