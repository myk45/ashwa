#version 330 core
// 3x3 tent upsample; additively blended into the next larger level.
in vec2 v_uv;

uniform sampler2D u_source;
uniform vec2 u_texel;

out vec4 o_color;

void main() {
    vec3 sum = vec3(0.0);
    sum += texture(u_source, v_uv + vec2(-1, 1) * u_texel).rgb;
    sum += texture(u_source, v_uv + vec2(0, 1) * u_texel).rgb * 2.0;
    sum += texture(u_source, v_uv + vec2(1, 1) * u_texel).rgb;
    sum += texture(u_source, v_uv + vec2(-1, 0) * u_texel).rgb * 2.0;
    sum += texture(u_source, v_uv).rgb * 4.0;
    sum += texture(u_source, v_uv + vec2(1, 0) * u_texel).rgb * 2.0;
    sum += texture(u_source, v_uv + vec2(-1, -1) * u_texel).rgb;
    sum += texture(u_source, v_uv + vec2(0, -1) * u_texel).rgb * 2.0;
    sum += texture(u_source, v_uv + vec2(1, -1) * u_texel).rgb;
    o_color = vec4(sum / 16.0, 1.0);
}
