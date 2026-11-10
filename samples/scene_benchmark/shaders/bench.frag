#version 450

layout(location = 0) in vec3 v_normal;
layout(location = 0) out vec4 out_color;

void main() {
    const vec3 normal = normalize(v_normal);
    out_color = vec4(vec3(0.22) + vec3(0.55) * abs(normal), 1.0);
}
