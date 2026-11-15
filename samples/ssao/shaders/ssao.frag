#version 450

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;

layout(set = 0, binding = 0) uniform sampler2D depth_texture;

layout(set = 0, binding = 1) uniform InverseProjection {
    mat4 inverse_projection;
} inverse_camera;

layout(set = 0, binding = 2) uniform Projection {
    mat4 projection;
} camera_projection;

layout(set = 0, binding = 3) uniform Params {
    vec4 params;  // radius, bias, intensity, unused
} params;

const int kSampleCount = 12;
const vec3 kKernel[kSampleCount] = vec3[](
    vec3( 0.5381, 0.1856, 0.4319),
    vec3( 0.1379, 0.2486, 0.4430),
    vec3( 0.3371, 0.5679, 0.0057),
    vec3(-0.6999, -0.0451, 0.0019),
    vec3( 0.0689, -0.1598, 0.8547),
    vec3( 0.0560, 0.0069, 0.1843),
    vec3(-0.0146, 0.1402, 0.0762),
    vec3( 0.0100, -0.1924, 0.0344),
    vec3(-0.3577, -0.5301, 0.4358),
    vec3(-0.3169, 0.1063, 0.0158),
    vec3( 0.0103, -0.5869, 0.0046),
    vec3(-0.0897, -0.4940, 0.3287));

vec3 view_position(vec2 uv, float depth) {
    vec2 ndc = vec2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0);
    vec4 view = inverse_camera.inverse_projection * vec4(ndc, depth, 1.0);
    return view.xyz / view.w;
}

void main() {
    vec2 uv = vec2(v_uv.x, 1.0 - v_uv.y);
    float depth = texture(depth_texture, uv).r;
    if (depth >= 0.99999) {
        out_color = vec4(1.0);
        return;
    }

    vec3 position = view_position(uv, depth);
    vec3 normal = normalize(cross(dFdx(position), dFdy(position)));
    if (dot(normal, -position) < 0.0) {
        normal = -normal;
    }

    float jitter = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) *
                        43758.5453);
    float angle = jitter * 6.2831853;
    vec3 random_dir = vec3(cos(angle), sin(angle), 0.0);
    vec3 tangent = normalize(random_dir - normal * dot(random_dir, normal));
    vec3 bitangent = cross(normal, tangent);
    mat3 tbn = mat3(tangent, bitangent, normal);

    float radius = params.params.x;
    float depth_bias = params.params.y;
    float occlusion = 0.0;
    for (int i = 0; i < kSampleCount; ++i) {
        vec3 sample_pos = position + tbn * kKernel[i] * radius;
        vec4 offset = camera_projection.projection * vec4(sample_pos, 1.0);
        vec2 sample_uv = vec2(offset.x * 0.5 + 0.5, 0.5 - offset.y * 0.5);
        if (sample_uv.x < 0.0 || sample_uv.x > 1.0 ||
            sample_uv.y < 0.0 || sample_uv.y > 1.0) {
            continue;
        }
        float sample_depth = texture(depth_texture, sample_uv).r;
        vec3 sample_view = view_position(sample_uv, sample_depth);
        float range_check = smoothstep(0.0, 1.0, radius /
            max(abs(position.z - sample_view.z), 1e-4));
        if (sample_view.z >= position.z + depth_bias) {
            occlusion += range_check;
        }
    }
    occlusion = 1.0 - occlusion / float(kSampleCount);
    out_color = vec4(vec3(occlusion), 1.0);
}
