#version 450

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;

layout(set = 0, binding = 0) uniform sampler2DArray albedo;

layout(set = 0, binding = 3) uniform LayerParams {
    vec4 params;  // x = layer count, y = columns, z = rows
} layers;

void main() {
    const float count = layers.params.x;
    const float columns = layers.params.y;
    const float rows = layers.params.z;
    const vec2 cell = vec2(v_uv.x * columns, v_uv.y * rows);
    const int layer = int(floor(cell.y) * columns + floor(cell.x));
    if (layer >= int(count)) {
        discard;
    }
    const vec2 cell_uv = fract(cell);
    const vec2 scale = vec2(columns, rows);
    out_color = textureGrad(albedo, vec3(cell_uv, float(layer)),
                            dFdx(v_uv) * scale, dFdy(v_uv) * scale);
}
