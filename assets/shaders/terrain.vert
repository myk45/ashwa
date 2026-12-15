#version 330 core
#include "common.glsl"
#include "terrain.glsl"

layout(location = 0) in vec3 a_position;  // x,z in [0,1] across the patch; y < 0 marks skirt vertices
layout(location = 11) in vec4 a_extra;    // patch origin x, z, size, unused

out vec3 v_worldPos;

void main() {
    vec2 xz = a_extra.xy + a_position.xz * a_extra.z;
    float h = terrainHeight(xz);
    if (a_position.y < 0.0) h -= 3.0;  // skirt hides cracks between patch resolutions
    v_worldPos = vec3(xz.x, h, xz.y);
    gl_Position = u_viewProj * vec4(v_worldPos, 1.0);
}
