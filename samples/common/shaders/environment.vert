#version 450

layout(location = 0) in vec3 in_position;
layout(location = 0) out vec2 v_uv;

void main() {
    const vec2 corner = vec2((gl_VertexIndex << 1) & 2,
                             gl_VertexIndex & 2) +
                        in_position.xy * 0.0;
    v_uv = corner;
    gl_Position = vec4(corner * 2.0 - 1.0, 0.0, 1.0);
}
