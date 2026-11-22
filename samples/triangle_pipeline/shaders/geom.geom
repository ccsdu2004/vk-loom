#version 450

// Adapted from vulkan-cpp-demo shader/geom-mesh-geom/shader.geom (zlib
// license); altered for Loom's world-transform binding and pass-through
// varying setup.

layout(triangles) in;
layout(line_strip, max_vertices = 9) out;

void main() {
    const vec4 p0 = gl_in[0].gl_Position;
    const vec4 p1 = gl_in[1].gl_Position;
    const vec4 p2 = gl_in[2].gl_Position;
    const vec4 midpoint = (p0 + p1 + p2) / 3.0;

    // Emit the three edges meeting at the triangle midpoint.
    gl_Position = p0;
    EmitVertex();
    gl_Position = p1;
    EmitVertex();
    gl_Position = midpoint;
    EmitVertex();

    gl_Position = p1;
    EmitVertex();
    gl_Position = p2;
    EmitVertex();
    gl_Position = midpoint;
    EmitVertex();

    gl_Position = midpoint;
    EmitVertex();
    gl_Position = p2;
    EmitVertex();
    gl_Position = p0;
    EmitVertex();

    EndPrimitive();
}
