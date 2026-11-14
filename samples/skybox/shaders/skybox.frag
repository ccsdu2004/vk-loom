#version 450

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;

layout(set = 0, binding = 0) uniform sampler2DArray sky;
layout(set = 0, binding = 1) uniform Camera {
    mat4 inverse_view_projection;
} camera;

// Converts a world-space direction to (face layer, face uv) for the six
// faces stored in the order posx, negx, posy, negy, posz, negz.
vec3 sampleDirection(vec3 direction) {
    const vec3 abs_dir = abs(direction);
    vec2 uv;
    int layer;
    if (abs_dir.x >= abs_dir.y && abs_dir.x >= abs_dir.z) {
        if (direction.x > 0.0) {
            layer = 0;
            uv = vec2(-direction.z, -direction.y) / abs_dir.x;
        } else {
            layer = 1;
            uv = vec2(direction.z, -direction.y) / abs_dir.x;
        }
    } else if (abs_dir.y >= abs_dir.z) {
        if (direction.y > 0.0) {
            layer = 2;
            uv = vec2(direction.x, direction.z) / abs_dir.y;
        } else {
            layer = 3;
            uv = vec2(direction.x, -direction.z) / abs_dir.y;
        }
    } else {
        if (direction.z > 0.0) {
            layer = 4;
            uv = vec2(direction.x, -direction.y) / abs_dir.z;
        } else {
            layer = 5;
            uv = vec2(-direction.x, -direction.y) / abs_dir.z;
        }
    }
    uv = uv * 0.5 + 0.5;
    // The cubemap face mapping already puts +Y at the top of the +Z face,
    // which matches stb_image's top-down row order.
    return vec3(uv, float(layer));
}

void main() {
    const vec2 ndc = v_uv * 2.0 - 1.0;
    const vec4 near_point =
        camera.inverse_view_projection * vec4(ndc, 0.0, 1.0);
    const vec4 far_point =
        camera.inverse_view_projection * vec4(ndc, 1.0, 1.0);
    const vec3 direction = normalize(far_point.xyz / far_point.w -
                                     near_point.xyz / near_point.w);
    out_color = texture(sky, sampleDirection(direction));
}
