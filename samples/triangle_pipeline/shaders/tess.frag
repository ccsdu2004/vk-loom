#version 450

layout(location = 0) in vec3 te_position;
layout(location = 0) out vec4 out_color;

void main() {
    const float height = clamp(te_position.y + 0.5, 0.0, 1.0);
    out_color = vec4(1.0 - height, 0.35 + 0.4 * height, height, 1.0);
}
