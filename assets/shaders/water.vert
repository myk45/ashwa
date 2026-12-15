#version 330 core
#include "common.glsl"
layout(location = 0) in vec3 a_position;
layout(location = 11) in vec4 a_extra;  // center x, z, half size, water level
out vec3 v_worldPos;
void main() {
    vec2 xz = a_extra.xy + (a_position.xz * 2.0 - 1.0) * a_extra.z;
    v_worldPos = vec3(xz.x, a_extra.w, xz.y);
    gl_Position = u_viewProj * vec4(v_worldPos, 1.0);
}
