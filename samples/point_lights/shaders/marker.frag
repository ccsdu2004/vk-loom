#version 450

layout(set = 0, binding = 3) uniform Tint {
    vec4 color;
} tint;

layout(location = 0) out vec4 out_color;

void main() {
    out_color = vec4(tint.color.rgb, 1.0);
}
