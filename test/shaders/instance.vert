#version 450

layout(location = 0) in vec3 in_position;
layout(location = 3) in vec4 in_instance_row0;
layout(location = 4) in vec4 in_instance_row1;
layout(location = 5) in vec4 in_instance_row2;
layout(location = 6) in vec4 in_instance_row3;

void main() {
    mat4 instance = mat4(in_instance_row0, in_instance_row1,
                         in_instance_row2, in_instance_row3);
    gl_Position = instance * vec4(in_position, 1.0);
}
