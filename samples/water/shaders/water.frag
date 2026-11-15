#version 450

layout(location = 0) in vec3 frag_world;
layout(location = 1) in vec3 frag_normal;
layout(location = 2) in vec2 frag_uv;

layout(set = 0, binding = 4) uniform CameraPosition {
    vec4 position;
} camera_position;

layout(set = 0, binding = 5) uniform sampler2D pattern_texture;

layout(location = 0) out vec4 out_color;

void main() {
    vec3 n = normalize(frag_normal);
    vec3 view_dir = normalize(camera_position.position.xyz - frag_world);
    float fresnel = pow(1.0 - max(dot(n, view_dir), 0.0), 3.0);

    vec3 reflect_dir = reflect(-view_dir, n);
    vec3 sky = mix(vec3(0.10, 0.17, 0.26), vec3(0.52, 0.68, 0.86),
                   clamp(reflect_dir.y * 0.5 + 0.5, 0.0, 1.0));
    vec3 deep = vec3(0.025, 0.10, 0.14);
    float ripples = 0.5 + 0.5 * sin(frag_uv.x * 9.0) *
                              cos(frag_uv.y * 7.0);
    vec3 pattern = texture(pattern_texture, frag_uv * 1.7).rgb;
    vec3 color = mix(deep, sky, clamp(fresnel + 0.18, 0.0, 1.0));
    color += vec3(0.10, 0.16, 0.18) * ripples * 0.25;
    color *= mix(vec3(1.0), pattern * 1.35, 0.35);

    vec3 sun_dir = normalize(vec3(-0.45, 0.85, 0.35));
    vec3 half_dir = normalize(sun_dir + view_dir);
    color += vec3(1.0, 0.92, 0.75) *
             pow(max(dot(n, half_dir), 0.0), 220.0) * 0.9;

    out_color = vec4(color, 0.72);
}
