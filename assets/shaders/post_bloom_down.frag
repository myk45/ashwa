#version 330 core
// 13-tap downsample (Jimenez 2014). The first pass also extracts bright areas.
in vec2 v_uv;

uniform sampler2D u_source;
uniform vec2 u_texel;
uniform int u_prefilter;

out vec4 o_color;

vec3 tap(vec2 offset) { return texture(u_source, v_uv + offset * u_texel).rgb; }

void main() {
    vec3 a = tap(vec2(-2, 2)), b = tap(vec2(0, 2)), c = tap(vec2(2, 2));
    vec3 d = tap(vec2(-2, 0)), e = tap(vec2(0, 0)), f = tap(vec2(2, 0));
    vec3 g = tap(vec2(-2, -2)), h = tap(vec2(0, -2)), i = tap(vec2(2, -2));
    vec3 j = tap(vec2(-1, 1)), k = tap(vec2(1, 1)), l = tap(vec2(-1, -1)), m = tap(vec2(1, -1));
    vec3 color = e * 0.125 + (a + c + g + i) * 0.03125 + (b + d + f + h) * 0.0625 + (j + k + l + m) * 0.125;
    if (u_prefilter == 1) {
        float brightness = max(color.r, max(color.g, color.b));
        const float threshold = 1.6;
        const float knee = 0.4;
        float soft = clamp(brightness - threshold + knee, 0.0, 2.0 * knee);
        soft = soft * soft / (4.0 * knee + 1e-4);
        float contribution = max(soft, brightness - threshold) / max(brightness, 1e-4);
        color *= contribution;
        color = min(color, vec3(40.0));  // tame fireflies from tiny bright specks
    }
    o_color = vec4(color, 1.0);
}
