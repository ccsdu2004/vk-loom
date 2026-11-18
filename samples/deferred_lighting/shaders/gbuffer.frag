#version 450

layout(location = 0) in vec3 frag_normal;
layout(location = 1) in vec3 frag_world;

layout(set = 0, binding = 3) uniform Tint {
    vec4 color;
} tint;

layout(location = 0) out vec4 out_albedo;
layout(location = 1) out vec4 out_normal;
layout(location = 2) out vec4 out_position;

void main() {
    out_albedo = vec4(tint.color.rgb, 1.0);
    out_normal = vec4(normalize(frag_normal), 1.0);
    out_position = vec4(frag_world, 1.0);
}
