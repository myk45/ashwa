#version 330 core
// Depth-aware 4x4 blur that removes AO noise without bleeding across silhouettes.
in vec2 v_uv;

uniform sampler2D u_source;
uniform sampler2D u_depth;
uniform vec2 u_texel;

out vec4 o_color;

void main() {
    float center = texture(u_depth, v_uv).r;
    float sum = 0.0;
    float weight = 0.0;
    for (int x = -2; x < 2; ++x) {
        for (int y = -2; y < 2; ++y) {
            vec2 uv = v_uv + (vec2(float(x), float(y)) + 0.5) * u_texel;
            float d = texture(u_depth, uv).r;
            float w = 1.0 / (1.0 + abs(d - center) * 4000.0);
            sum += texture(u_source, uv).r * w;
            weight += w;
        }
    }
    float ao = sum / max(weight, 1e-4);
    o_color = vec4(ao, ao, ao, 1.0);
}
