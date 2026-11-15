#version 450

layout(location = 0) in vec3 frag_normal;
layout(location = 1) in vec3 frag_world;

layout(set = 0, binding = 3) uniform Lights {
    vec4 positions[4];
    vec4 colors[4];
} lights;

layout(set = 0, binding = 4) uniform Tint {
    vec4 color;
} tint;

layout(set = 0, binding = 5) uniform CameraPosition {
    vec4 position;
} camera_position;

layout(location = 0) out vec4 out_color;

void main() {
    vec3 n = normalize(frag_normal);
    vec3 albedo = tint.color.rgb;
    vec3 color = albedo * 0.10;

    for (int i = 0; i < 4; ++i) {
        vec3 to_light = lights.positions[i].xyz - frag_world;
        float distance = length(to_light);
        vec3 light_dir = to_light / max(distance, 1e-4);
        float attenuation = 1.0 / (1.0 + 0.12 * distance + 0.06 * distance * distance);

        float diffuse = max(dot(n, light_dir), 0.0);
        vec3 view_dir = normalize(camera_position.position.xyz - frag_world);
        vec3 half_dir = normalize(light_dir + view_dir);
        float specular = pow(max(dot(n, half_dir), 0.0), 48.0);

        color += (albedo * diffuse + vec3(0.35) * specular)
               * lights.colors[i].rgb * attenuation;
    }

    out_color = vec4(color, 1.0);
}
