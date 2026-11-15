#version 450

layout(location = 0) in vec3 frag_normal;
layout(location = 1) in vec3 frag_world;

layout(set = 0, binding = 0) uniform sampler2D face_pos_x;
layout(set = 0, binding = 7) uniform sampler2D face_neg_x;
layout(set = 0, binding = 8) uniform sampler2D face_pos_y;
layout(set = 0, binding = 9) uniform sampler2D face_neg_y;
layout(set = 0, binding = 10) uniform sampler2D face_pos_z;
layout(set = 0, binding = 11) uniform sampler2D face_neg_z;

layout(set = 0, binding = 3) uniform CameraPosition {
    vec4 position;
} camera_position;

layout(location = 0) out vec4 out_color;

void main() {
    vec3 n = normalize(frag_normal);
    vec3 view_dir = normalize(camera_position.position.xyz - frag_world);
    vec3 reflection = reflect(-view_dir, n);

    float ax = abs(reflection.x);
    float ay = abs(reflection.y);
    float az = abs(reflection.z);
    float ma = max(max(ax, ay), az);

    vec2 uv;
    vec3 color;
    if (ax >= ay && ax >= az) {
        if (reflection.x > 0.0) {
            uv = vec2(0.5 - 0.5 * reflection.z / ma,
                      0.5 - 0.5 * reflection.y / ma);
            color = texture(face_pos_x, uv).rgb;
        } else {
            uv = vec2(0.5 + 0.5 * reflection.z / ma,
                      0.5 - 0.5 * reflection.y / ma);
            color = texture(face_neg_x, uv).rgb;
        }
    } else if (ay >= az) {
        if (reflection.y > 0.0) {
            uv = vec2(0.5 + 0.5 * reflection.x / ma,
                      0.5 - 0.5 * reflection.z / ma);
            color = texture(face_pos_y, uv).rgb;
        } else {
            uv = vec2(0.5 - 0.5 * reflection.x / ma,
                      0.5 - 0.5 * reflection.z / ma);
            color = texture(face_neg_y, uv).rgb;
        }
    } else {
        if (reflection.z > 0.0) {
            uv = vec2(0.5 - 0.5 * reflection.x / ma,
                      0.5 - 0.5 * reflection.y / ma);
            color = texture(face_pos_z, uv).rgb;
        } else {
            uv = vec2(0.5 + 0.5 * reflection.x / ma,
                      0.5 - 0.5 * reflection.y / ma);
            color = texture(face_neg_z, uv).rgb;
        }
    }

    vec3 sky = mix(vec3(0.03, 0.05, 0.09),
                   vec3(0.20, 0.30, 0.46),
                   clamp(reflection.y * 0.5 + 0.5, 0.0, 1.0));
    float fresnel = pow(1.0 - max(dot(n, view_dir), 0.0), 3.0);
    vec3 final_color = color * 1.10 + sky * 0.45 +
                       vec3(0.08, 0.12, 0.20) * fresnel;
    out_color = vec4(final_color / (final_color + vec3(1.0)), 1.0);
}
