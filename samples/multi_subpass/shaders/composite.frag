#version 450

layout(input_attachment_index = 0, set = 0, binding = 0) uniform subpassInput scene_color;

layout(location = 0) out vec4 out_color;

void main() {
    const vec4 scene = subpassLoad(scene_color);
    const vec3 tint = vec3(0.85, 0.95, 1.0);
    out_color = vec4(scene.rgb * tint, 1.0);
}
