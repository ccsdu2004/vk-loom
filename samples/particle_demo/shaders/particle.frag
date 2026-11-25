#version 450

layout(location = 0) in vec2 frag_uv;
layout(location = 1) in vec4 frag_color;

layout(set = 0, binding = 2) uniform SoftParams {
    vec4 params;
} soft;

layout(set = 0, binding = 3) uniform sampler2D particle_texture;
layout(set = 0, binding = 4) uniform sampler2D scene_depth;

layout(location = 0) out vec4 out_color;

float linearizeDepth(float depth) {
    const float near_plane = soft.params.x;
    const float far_plane = soft.params.y;
    return (near_plane * far_plane) /
           (far_plane - depth * (far_plane - near_plane));
}

void main() {
    const float radius = length(frag_uv * 2.0 - 1.0);
    if (radius > 1.0) {
        discard;
    }
    const float core = smoothstep(1.0, 0.0, radius);
    const vec4 texel = texture(particle_texture, frag_uv);
    float alpha = core * frag_color.a * texel.a;
    if (soft.params.w > 0.5) {
        const vec2 screen_uv =
            gl_FragCoord.xy / vec2(textureSize(scene_depth, 0));
        const float scene_linear =
            linearizeDepth(texture(scene_depth, screen_uv).r);
        const float particle_linear = linearizeDepth(gl_FragCoord.z);
        alpha *= clamp((scene_linear - particle_linear) / soft.params.z,
                       0.0, 1.0);
    }
    out_color = vec4(frag_color.rgb * texel.rgb * alpha, alpha);
}
