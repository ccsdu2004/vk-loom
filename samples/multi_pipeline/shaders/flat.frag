#version 450

layout(location = 0) in vec3 v_normal;
layout(location = 1) in vec3 v_world_position;

layout(set = 0, binding = 3) uniform Tint {
    vec4 color;
} tint;

layout(location = 0) out vec4 out_color;

void main() {
    const vec3 normal = abs(normalize(v_normal));
    vec3 face_color;
    if (normal.x >= normal.y && normal.x >= normal.z) {
        face_color = vec3(0.95, 0.3, 0.2);
    } else if (normal.y >= normal.z) {
        face_color = vec3(0.25, 0.85, 0.35);
    } else {
        face_color = vec3(0.25, 0.5, 0.95);
    }
    out_color = vec4(face_color * tint.color.rgb, 1.0);
}
