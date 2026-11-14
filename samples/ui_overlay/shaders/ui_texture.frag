#version 450

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;

layout(set = 0, binding = 0) uniform sampler2D image;
layout(set = 0, binding = 1) uniform Tint {
    vec4 color;
} tint;

void main() {
    out_color = texture(image, v_uv) * tint.color;
}
