#version 450
#extension GL_EXT_nonuniform_qualifier : require

layout(binding = 0) uniform sampler2D textures[];

layout(location = 0) out vec4 out_color;

void main() {
    int index = nonuniformEXT(int(gl_FragCoord.x) & 1);
    out_color = texture(textures[index], vec2(0.5));
}
