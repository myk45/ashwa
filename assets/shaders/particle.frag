#version 330 core
in vec2 v_uv;
in vec4 v_color;
in float v_round;
in float v_glow;
in float v_soft;

uniform vec3 u_light;  // sun + sky light reaching the particles (linear HDR)

out vec4 o_color;

void main() {
    float alpha = v_color.a;
    if (v_round > 0.5) {
        float d = length(v_uv);
        if (d > 1.0) discard;
        if (v_soft > 0.5) {
            // a soft, slightly lumpy puff of dust
            float lump = 0.85 + 0.15 * sin(atan(v_uv.y, v_uv.x + 1e-4) * 5.0 + v_color.a * 40.0);
            alpha *= exp(-d * d * 3.2 / lump) * (1.0 - smoothstep(0.8, 1.0, d));
        } else {
            alpha *= 1.0 - smoothstep(0.55, 1.0, d);
        }
    } else {
        alpha *= 1.0 - abs(v_uv.x);
    }
    // Colours are authored in sRGB; the scene buffer is linear HDR. Glowing particles
    // (fireflies, sparks) ignore scene lighting and are bright enough to bloom.
    vec3 linear = pow(v_color.rgb, vec3(2.2));
    vec3 radiance = v_glow > 0.0 ? linear * v_glow : linear * u_light;
    o_color = vec4(radiance, alpha);
}
