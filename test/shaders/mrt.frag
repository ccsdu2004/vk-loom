#version 450

layout(location = 0) out vec4 out_color;
layout(location = 1) out vec4 out_aux;

void main() {
    out_color = vec4(1.0, 0.5, 0.2, 1.0);
    out_aux = vec4(0.2, 0.6, 1.0, 1.0);
}
