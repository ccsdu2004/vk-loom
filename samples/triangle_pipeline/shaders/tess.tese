#version 450

layout(triangles, equal_spacing, ccw) in;

layout(location = 0) in vec3 tc_position[];
layout(location = 0) out vec3 te_position;

void main() {
    vec4 position = gl_TessCoord.x * gl_in[0].gl_Position +
                    gl_TessCoord.y * gl_in[1].gl_Position +
                    gl_TessCoord.z * gl_in[2].gl_Position;

    // Bulge the patch slightly to make the tessellated geometry visible.
    position.xy *= 1.0 + 0.18 * sin(gl_TessCoord.x * 3.14159265);

    te_position = tc_position[0] * gl_TessCoord.x +
                  tc_position[1] * gl_TessCoord.y +
                  tc_position[2] * gl_TessCoord.z;

    gl_Position = position;
}
