#version 330 core
// FXAA (simplified 3.11 console variant). Luma is stored in alpha by the composite pass.
in vec2 v_uv;

uniform sampler2D u_source;
uniform vec2 u_texel;

out vec4 o_color;

void main() {
    vec4 center = texture(u_source, v_uv);
    float lumaM = center.a;
    float lumaNW = texture(u_source, v_uv + vec2(-1.0, -1.0) * u_texel).a;
    float lumaNE = texture(u_source, v_uv + vec2(1.0, -1.0) * u_texel).a;
    float lumaSW = texture(u_source, v_uv + vec2(-1.0, 1.0) * u_texel).a;
    float lumaSE = texture(u_source, v_uv + vec2(1.0, 1.0) * u_texel).a;
    float lumaMin = min(lumaM, min(min(lumaNW, lumaNE), min(lumaSW, lumaSE)));
    float lumaMax = max(lumaM, max(max(lumaNW, lumaNE), max(lumaSW, lumaSE)));
    if (lumaMax - lumaMin < max(0.0312, lumaMax * 0.125)) {
        o_color = vec4(center.rgb, 1.0);
        return;
    }
    vec2 dir = vec2(-((lumaNW + lumaNE) - (lumaSW + lumaSE)), (lumaNW + lumaSW) - (lumaNE + lumaSE));
    float reduce = max((lumaNW + lumaNE + lumaSW + lumaSE) * 0.03125, 1.0 / 128.0);
    float scale = 1.0 / (min(abs(dir.x), abs(dir.y)) + reduce);
    dir = clamp(dir * scale, vec2(-8.0), vec2(8.0)) * u_texel;
    vec3 a = 0.5 * (texture(u_source, v_uv + dir * (1.0 / 3.0 - 0.5)).rgb +
                    texture(u_source, v_uv + dir * (2.0 / 3.0 - 0.5)).rgb);
    vec3 b = a * 0.5 + 0.25 * (texture(u_source, v_uv - dir * 0.5).rgb + texture(u_source, v_uv + dir * 0.5).rgb);
    float lumaB = dot(b, vec3(0.299, 0.587, 0.114));
    o_color = vec4((lumaB < lumaMin || lumaB > lumaMax) ? a : b, 1.0);
}
