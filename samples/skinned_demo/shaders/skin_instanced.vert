#version 450

layout(location = 0) in vec3 in_position;
layout(location = 1) in vec3 in_normal;
layout(location = 2) in vec2 in_uv;
layout(location = 3) in uvec4 in_joints;
layout(location = 4) in vec4 in_weights;

layout(set = 0, binding = 0) readonly buffer JointMatrices {
    mat4 matrices[];
} joint_data;

layout(set = 0, binding = 1) uniform Transform {
    mat4 world;
} transform;

layout(set = 0, binding = 2) uniform Camera {
    mat4 view_projection;
} camera;

layout(set = 0, binding = 6) uniform FrameData {
    vec4 frame;  // time, instance_count, 0, 0
} frame_data;

layout(location = 0) out vec3 v_normal;
layout(location = 1) out vec3 v_world_position;
layout(location = 2) out vec2 v_uv;

const uint kMaxJoints = 128u;

void main() {
    uint base = gl_InstanceIndex * kMaxJoints;
    mat4 skin =
        in_weights.x * joint_data.matrices[base + in_joints.x] +
        in_weights.y * joint_data.matrices[base + in_joints.y] +
        in_weights.z * joint_data.matrices[base + in_joints.z] +
        in_weights.w * joint_data.matrices[base + in_joints.w];

    float angle = float(gl_InstanceIndex) * 2.39996323;
    float radius = 2.5;
    vec3 offset = vec3(cos(angle) * radius, 0.0, sin(angle) * radius);
    float spin = frame_data.frame.x * 0.35 + angle;
    float s = sin(spin);
    float c = cos(spin);

    vec4 world_base = transform.world * skin * vec4(in_position, 1.0);
    vec3 rotated = vec3(c * world_base.x - s * world_base.z, world_base.y,
                        s * world_base.x + c * world_base.z);
    vec4 world_position = vec4(rotated + offset, 1.0);
    gl_Position = camera.view_projection * world_position;
    v_uv = in_uv;
    vec3 normal = mat3(transform.world * skin) * in_normal;
    v_normal = vec3(c * normal.x - s * normal.z, normal.y,
                    s * normal.x + c * normal.z);
    v_world_position = world_position.xyz;
}
