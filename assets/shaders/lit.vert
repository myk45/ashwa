#version 330 core
// Static props (instanced) and skinned creatures (#define SKINNED). With SHADOW_PASS only
// the position is produced, using u_viewProj as the light's matrix.
#include "common.glsl"

layout(location = 0) in vec3 a_position;
layout(location = 1) in vec3 a_normal;
layout(location = 2) in vec4 a_color;
layout(location = 3) in vec2 a_uv;
layout(location = 4) in vec4 a_joints;
layout(location = 5) in vec4 a_weights;
layout(location = 6) in mat4 a_model;
layout(location = 10) in vec4 a_tint;
layout(location = 11) in vec4 a_extra;  // x: joint row (skinned), y: wind sway, z: seed

uniform sampler2D u_joints;  // 4 RGBA32F texels per joint matrix, one row per instance

out vec3 v_worldPos;
out vec3 v_normal;
out vec4 v_color;
out vec2 v_uv;
out vec3 v_localPos;
out vec4 v_tint;

mat4 jointMatrix(int row, int j) {
    return mat4(texelFetch(u_joints, ivec2(j * 4 + 0, row), 0), texelFetch(u_joints, ivec2(j * 4 + 1, row), 0),
                texelFetch(u_joints, ivec2(j * 4 + 2, row), 0), texelFetch(u_joints, ivec2(j * 4 + 3, row), 0));
}

void main() {
    vec4 world;
    vec3 n;
#ifdef SKINNED
    int row = int(a_extra.x + 0.5);
    mat4 skin = a_weights.x * jointMatrix(row, int(a_joints.x + 0.5)) +
                a_weights.y * jointMatrix(row, int(a_joints.y + 0.5)) +
                a_weights.z * jointMatrix(row, int(a_joints.z + 0.5)) +
                a_weights.w * jointMatrix(row, int(a_joints.w + 0.5));
    world = skin * vec4(a_position, 1.0);
    n = mat3(skin) * a_normal;
#else
    world = a_model * vec4(a_position, 1.0);
    n = mat3(a_model) * a_normal;
    if (a_extra.y > 0.0) {
        // Trees and plants: the whole plant leans with gusts, leaves flutter on top.
        vec3 root = a_model[3].xyz;
        float sway = a_uv.y * a_uv.y * a_extra.y;
        float gust = 0.6 + 0.4 * sin(u_time * 0.7 + root.x * 0.05 + root.z * 0.04) +
                     0.35 * sin(u_time * 1.9 + root.x * 0.11);
        vec2 wind = u_wind * gust;
        float flutter = 0.0;
        int matId = int(a_uv.x + 0.5);
        if (matId == 8 || matId == 14) flutter = 0.03 * sin(u_time * 7.0 + dot(world.xyz, vec3(3.1, 2.3, 1.7)));
        world.xz += wind * sway * 0.35 + flutter * a_uv.y;
        world.y += flutter * 0.5 - dot(wind, wind) * sway * 0.03;
    }
#endif
    v_worldPos = world.xyz;
    v_normal = n;
    v_color = a_color;
    v_uv = a_uv;
    v_localPos = a_position;
    v_tint = a_tint;
    gl_Position = u_viewProj * world;
}
