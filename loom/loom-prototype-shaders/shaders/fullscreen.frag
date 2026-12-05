#version 450

// Pass-through fullscreen sampling shader. Bind the source texture at binding
// 0; a prototype can start from this and swap the body for real post effects.

layout(location = 0) in vec2 v_uv;

layout(set = 0, binding = 0) uniform sampler2D source_texture;

layout(location = 0) out vec4 out_color;

void main() {
    out_color = texture(source_texture, v_uv);
}
