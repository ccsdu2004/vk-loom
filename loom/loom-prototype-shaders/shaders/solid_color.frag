#version 450

// Solid base color with a gentle single-light diffuse term. The normal input
// keeps the preset valid for the normal-bearing meshes produced by the
// importer, so the pipeline matches the mesh vertex layout.

layout(location = 0) in vec3 v_normal;

layout(set = 0, binding = 3) uniform MaterialParams {
    vec4 color;
} material;

layout(location = 0) out vec4 out_color;

void main() {
    const vec3 normal = normalize(v_normal);
    const vec3 light = normalize(vec3(0.4, 0.8, 1.0));
    const float diffuse = max(dot(normal, light), 0.0);
    out_color = vec4(material.color.rgb * (0.35 + 0.65 * diffuse),
                     material.color.a);
}
