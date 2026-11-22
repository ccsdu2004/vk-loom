#version 450

// Adapted from vulkan-cpp-demo shader/geom-mesh-tess/shader.tesc (zlib
// license); altered to forward an object-space varying.

layout(vertices = 3) out;

layout(location = 0) in vec3 v_position[];
layout(location = 0) out vec3 tc_position[];

void main() {
    if (gl_InvocationID == 0) {
        gl_TessLevelInner[0] = 3.0;
        gl_TessLevelOuter[0] = 3.0;
        gl_TessLevelOuter[1] = 4.0;
        gl_TessLevelOuter[2] = 5.0;
    }
    gl_out[gl_InvocationID].gl_Position =
        gl_in[gl_InvocationID].gl_Position;
    tc_position[gl_InvocationID] = v_position[gl_InvocationID];
}
