#version 450

layout(location = 0) in vec3 in_position;

void main() {
    gl_Position = vec4(in_position.xy * 1.8, 0.0, 1.0);
}
