#version 330 core
#include "common.glsl"

in vec3 v_worldPos;
in vec3 v_normal;
in vec3 v_color;
in vec3 v_rootColor;
in float v_t;
in float v_ao;
in float v_flower;
in vec3 v_flowerColor;

uniform int u_grassShadows;

out vec4 o_color;

void main() {
    vec3 n = normalize(v_normal);
    if (!gl_FrontFacing) n = normalize(vec3(-n.x, n.y, -n.z));
    // stems darken toward the roots, where the blades crowd together
    float up = smoothstep(0.0, 0.75, v_t);
    vec3 albedo = mix(v_rootColor, v_color, up);
    bool flower = v_flower > 0.5 && v_t > 0.84;
    if (flower) albedo = v_flowerColor * 0.8;
    float ao = mix(0.22, 1.0, pow(v_t, 0.8)) * v_ao;

    vec3 L = u_sunDir;
    vec3 V = normalize(u_cameraPos - v_worldPos);
    float shadow = u_grassShadows == 1 ? shadowFactor(v_worldPos, vec3(0.0, 1.0, 0.0)) : 1.0;
    // light falls on the field from above; lower blades are shaded by the ones above them
    float NoL = dot(n, L);
    float diffuse = max(NoL, 0.0) * 0.75 + 0.25 * max(L.y, 0.0);
    diffuse *= mix(0.35, 1.0, up);
    // thin blades let light through: strongest looking toward the sun
    float back = pow(max(dot(-V, L), 0.0), 3.0);
    float transmit = (abs(NoL) * 0.18 + back * 0.85) * v_t;
    vec3 trans = albedo * vec3(1.05, 1.25, 0.55) * transmit;
    // waxy sheen along the blade
    vec3 H = normalize(L + V);
    float spec = pow(max(dot(n, H), 0.0), 28.0) * 0.18 * v_t * (flower ? 0.3 : 1.0);
    vec3 color = u_sunColor * shadow * (albedo * diffuse + trans + vec3(spec));
    color += albedo * ambientLight(n) * ao;
    o_color = vec4(applyFog(color, v_worldPos), 1.0);
}
