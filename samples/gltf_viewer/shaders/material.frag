#version 450

layout(location = 0) in vec3 frag_normal;
layout(location = 1) in vec2 frag_uv;
layout(location = 2) in vec3 frag_world;
layout(location = 3) in vec4 frag_tangent;

layout(set = 0, binding = 0) uniform sampler2D albedo_texture;
layout(set = 0, binding = 7) uniform sampler2D normal_texture;
layout(set = 0, binding = 8) uniform sampler2D occlusion_texture;
layout(set = 0, binding = 9) uniform sampler2D emissive_texture;

layout(set = 0, binding = 3) uniform BaseColor {
    vec4 factor;
} base_color;

layout(set = 0, binding = 4) uniform MaterialParams {
    vec4 params;  // metallic, roughness, normal_scale, occlusion_strength
} material_params;

layout(set = 0, binding = 5) uniform Emissive {
    vec4 factor_and_cutoff;  // rgb emissive, a alpha cutoff
} emissive;

layout(set = 0, binding = 6) uniform CameraPosition {
    vec4 position;
} camera_position;

layout(location = 0) out vec4 out_color;

void main() {
    vec4 albedo = texture(albedo_texture, frag_uv) * base_color.factor;
    if (albedo.a < emissive.factor_and_cutoff.w) {
        discard;
    }

    float normal_scale = material_params.params.z;
    vec3 tangent_normal = texture(normal_texture, frag_uv).xyz * 2.0 - 1.0;
    tangent_normal.xy *= normal_scale;

    vec3 n = normalize(frag_normal);
    vec3 t = normalize(frag_tangent.xyz -
                       n * dot(n, frag_tangent.xyz));
    vec3 b = cross(n, t) * frag_tangent.w;
    n = normalize(mat3(t, b, n) * tangent_normal);

    float occlusion = mix(
        1.0, texture(occlusion_texture, frag_uv).r,
        material_params.params.w);

    vec3 light_dir = normalize(vec3(-0.45, 0.8, 0.6));
    vec3 view_dir = normalize(camera_position.position.xyz - frag_world);
    vec3 half_dir = normalize(light_dir + view_dir);

    float metallic = material_params.params.x;
    float roughness = clamp(material_params.params.y, 0.08, 1.0);
    float diffuse = max(dot(n, light_dir), 0.0);
    float specular = pow(max(dot(n, half_dir), 0.0),
                         mix(128.0, 8.0, roughness));

    vec3 color = albedo.rgb * (diffuse * 1.05 + 0.20);
    color += vec3(mix(0.08, 0.7, metallic)) * specular *
             (1.0 - roughness) * 0.8;
    color *= occlusion;
    color += texture(emissive_texture, frag_uv).rgb *
             emissive.factor_and_cutoff.rgb;

    color *= 1.2;
    color = color / (color + vec3(1.0));
    out_color = vec4(color, albedo.a);
}
