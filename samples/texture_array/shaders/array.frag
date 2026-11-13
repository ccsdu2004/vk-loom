#version 450

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;

layout(set = 0, binding = 0) uniform sampler2DArray albedo;

void main() {
    const int layer = int(clamp(floor(v_uv.x * 2.0), 0.0, 1.0));
    const vec2 uv = vec2(fract(v_uv.x * 2.0), v_uv.y);
    out_color = texture(albedo, vec3(uv, float(layer)));
}
