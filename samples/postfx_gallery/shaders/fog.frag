#version 450

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;

layout(set = 0, binding = 0) uniform sampler2D scene_color;
layout(set = 0, binding = 7) uniform sampler2D depth_texture;

layout(set = 0, binding = 1) uniform InverseViewProjection {
    mat4 inverse_view_projection;
} inverse_camera;

layout(set = 0, binding = 2) uniform Params {
    vec4 params;  // time, density, falloff, unused
} params;

layout(set = 0, binding = 3) uniform CameraPosition {
    vec4 position;
} camera_position;

void main() {
    vec2 uv = vec2(v_uv.x, 1.0 - v_uv.y);
    vec3 scene = texture(scene_color, uv).rgb;
    float depth = texture(depth_texture, uv).r;

    vec2 ndc = vec2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0);
    vec4 world = inverse_camera.inverse_view_projection *
                 vec4(ndc, depth, 1.0);
    world.xyz /= world.w;
    vec3 ray = world.xyz - camera_position.position.xyz;
    float distance = length(ray);
    vec3 direction = ray / max(distance, 1e-4);

    float density = params.params.y;
    float falloff = params.params.z;
    float time = params.params.x;
    float accum = 0.0;
    const int kSteps = 24;
    for (int i = 0; i < kSteps; ++i) {
        float t = distance * (float(i) + 0.5) / float(kSteps);
        vec3 p = camera_position.position.xyz + direction * t;
        float height_fog = exp(-max(p.y + 1.0, 0.0) * falloff);
        float noise = 0.72 + 0.28 * sin(p.x * 0.8 + time * 0.4) *
                              cos(p.z * 0.7 - time * 0.3);
        accum += height_fog * noise * density * distance / float(kSteps);
    }

    float transmittance = exp(-accum);
    vec3 fog_color = vec3(0.55, 0.64, 0.78);
    vec3 color = scene * transmittance + fog_color * (1.0 - transmittance);
    out_color = vec4(color, 1.0);
}
