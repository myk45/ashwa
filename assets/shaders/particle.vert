#version 330 core
// Camera-facing (or velocity-stretched) instanced quads.

layout(location = 0) in vec2 a_corner;    // [-1,1]^2
layout(location = 1) in vec4 a_posSize;   // xyz world, w half-size
layout(location = 2) in vec4 a_color;     // sRGB + alpha
layout(location = 3) in vec4 a_stretch;   // xyz direction, w stretch (0 = round billboard)
layout(location = 4) in vec4 a_extra;     // x glow (emissive multiplier)

uniform mat4 u_viewProj;
uniform vec3 u_camRight;
uniform vec3 u_camUp;
uniform vec3 u_camForward;

out vec2 v_uv;
out vec4 v_color;
out float v_round;
out float v_glow;
out float v_soft;

void main() {
    vec3 right = u_camRight;
    vec3 up = u_camUp;
    v_round = 1.0;
    if (a_stretch.w > 0.0) {
        up = normalize(a_stretch.xyz) * a_stretch.w;
        right = normalize(cross(normalize(a_stretch.xyz), u_camForward));
        v_round = 0.0;
    }
    vec3 world = a_posSize.xyz + (right * a_corner.x + up * a_corner.y) * a_posSize.w;
    v_uv = a_corner;
    v_color = a_color;
    v_glow = a_extra.x;
    v_soft = a_extra.y;
    gl_Position = u_viewProj * vec4(world, 1.0);
}
