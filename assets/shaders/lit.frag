#version 330 core
// Physically based shading with per-vertex materials (id in uv.x).
#include "common.glsl"

in vec3 v_worldPos;
in vec3 v_normal;
in vec4 v_color;
in vec2 v_uv;
in vec3 v_localPos;
in vec4 v_tint;

uniform float u_emissiveScale;
const int kMaxLights = 8;
uniform int u_lightCount;
uniform vec4 u_lightPosRadius[kMaxLights];
uniform vec3 u_lightColor[kMaxLights];

out vec4 o_color;

#ifdef SHADOW_PASS
void main() { o_color = vec4(1.0); }
#else

void main() {
    int mat = int(v_uv.x + 0.5);
    vec3 albedo = v_color.rgb * v_tint.rgb;
    vec3 geomN = normalize(v_normal);
    vec3 n = gl_FrontFacing ? geomN : -geomN;
    vec3 V = normalize(u_cameraPos - v_worldPos);
    vec3 L = u_sunDir;
    float shadow = shadowFactor(v_worldPos, n);

    float roughness = 0.7;
    vec3 f0 = vec3(0.04);
    float sheen = 0.0;
    float wrap = 0.0;
    float translucency = 0.0;
    float ao = 1.0;
    float metallic = 0.0;

    if (mat == 0) {         // coat: short hair, velvety sheen
        float grain = vnoise(v_localPos.xz * 140.0 + v_localPos.y * 37.0);
        albedo *= 0.94 + 0.12 * grain;
        roughness = 0.5; f0 = vec3(0.028); sheen = 0.55; wrap = 0.25;
    } else if (mat == 1) {  // hair: Kajiya-Kay strands (normal holds the strand tangent)
        vec3 T = normalize(v_normal);
        float t = v_uv.y;
        albedo *= mix(0.55, 1.08, smoothstep(0.0, 0.7, t));
        float TdotL = dot(T, L);
        float TdotV = dot(T, V);
        float sinTL = sqrt(max(1.0 - TdotL * TdotL, 0.0));
        float diffuse = mix(0.25, 1.0, sinTL);
        vec3 H = normalize(L + V);
        vec3 T1 = normalize(T + vec3(0.0, 0.08, 0.0));
        float th = dot(T1, H);
        float spec1 = pow(sqrt(max(1.0 - th * th, 0.0)), 90.0);
        float th2 = dot(normalize(T - vec3(0.0, 0.1, 0.0)), H);
        float spec2 = pow(sqrt(max(1.0 - th2 * th2, 0.0)), 24.0) * 0.6;
        float hash = hash12(floor(v_localPos.xz * 400.0));
        vec3 spec = (vec3(0.18) * spec1 + albedo * spec2 * (0.7 + 0.6 * hash)) * (0.4 + 0.6 * t);
        vec3 amb = albedo * ambientLight(vec3(0.0, 1.0, 0.0)) * 0.9 * (0.6 + 0.4 * t);
        vec3 c = amb + u_sunColor * shadow * (albedo * diffuse * 0.75 + spec) * 0.9;
        o_color = vec4(applyFog(c, v_worldPos), 1.0);
        return;
    } else if (mat == 2) {  // hoof
        roughness = 0.4; f0 = vec3(0.04);
    } else if (mat == 3) {  // eye: wet and glossy
        roughness = 0.06; f0 = vec3(0.06);
    } else if (mat == 4) {  // muzzle skin
        roughness = 0.38; f0 = vec3(0.035); sheen = 0.2;
    } else if (mat == 5) {  // horn / antler
        roughness = 0.45;
    } else if (mat == 6) {  // cloth
        roughness = 0.85; sheen = 0.35; wrap = 0.3;
    } else if (mat == 7) {  // wool
        float curl = vnoise(v_localPos.xz * 60.0 + v_localPos.y * 50.0);
        albedo *= 0.85 + 0.25 * curl;
        roughness = 0.95; sheen = 0.8; wrap = 0.55; ao = 0.85 + 0.15 * curl;
    } else if (mat == 8) {  // leaves
        float var = hash12(floor(v_worldPos.xz * 1.7) + floor(v_worldPos.y * 2.0));
        albedo *= 0.82 + 0.36 * var;
        roughness = 0.55; translucency = 0.55; wrap = 0.35;
        ao = mix(0.55, 1.0, clamp(v_uv.y * 1.2, 0.0, 1.0));
    } else if (mat == 9) {  // bark
        float g = fbm3(vec2(v_localPos.x * 9.0 + v_localPos.z * 9.0, v_localPos.y * 2.5));
        albedo *= 0.65 + 0.6 * g;
        roughness = 0.9;
    } else if (mat == 10) { // stone
        float g = fbm3(v_worldPos.xz * 1.3 + v_worldPos.y * 0.9);
        float lichen = smoothstep(0.62, 0.75, fbm3(v_worldPos.xz * 0.6 + v_worldPos.y * 0.7 + 4.0)) * smoothstep(-0.2, 0.6, n.y);
        albedo = mix(albedo * (0.75 + 0.45 * g), vec3(0.35, 0.4, 0.18), lichen * 0.6);
        roughness = 0.82;
    } else if (mat == 11) { // wood
        float g = vnoise(vec2(v_localPos.y * 4.0, (v_localPos.x + v_localPos.z) * 40.0));
        albedo *= 0.8 + 0.35 * g;
        roughness = 0.75;
    } else if (mat == 12) { // glowing (windows, flames)
        roughness = 0.6;
    } else if (mat == 13) { // metal
        roughness = 0.35; metallic = 1.0;
    } else if (mat == 14) { // petals
        roughness = 0.5; translucency = 0.6; wrap = 0.4;
    } else if (mat == 16) { // feathers
        roughness = 0.6; sheen = 0.3;
    } else {
        roughness = 0.88;
    }

    f0 = mix(f0, albedo, metallic);
    vec3 diffuseColor = albedo * (1.0 - metallic);
    float a = roughness * roughness;
    vec3 H = normalize(L + V);
    float NoL = dot(n, L);
    float NoV = max(dot(n, V), 1e-3);
    float NoH = max(dot(n, H), 0.0);
    float VoH = max(dot(V, H), 0.0);
    float diffuseTerm = max((NoL + wrap) / ((1.0 + wrap) * (1.0 + wrap)), 0.0);
    float nl = max(NoL, 0.0);
    vec3 F = F_Schlick(f0, VoH);
    vec3 specular = D_GGX(NoH, a) * V_SmithGGX(NoV, nl, a) * F * nl;
    vec3 sheenTerm = sheen * (albedo * 0.6 + 0.25) * D_Charlie(NoH, 0.45) * 0.25 * nl;
    vec3 direct = diffuseColor / PI * PI * diffuseTerm * (1.0 - F) + specular + sheenTerm;
    // light through leaves and petals when the sun is behind them
    float back = pow(max(dot(-V, L), 0.0), 3.0) * translucency;
    direct += albedo * vec3(1.0, 1.05, 0.7) * back * 1.4 * max(-NoL, 0.0) + albedo * translucency * 0.15 * max(-NoL, 0.0);
    vec3 color = u_sunColor * direct * shadow;

    vec3 ambient = ambientLight(n) * diffuseColor * ao;
    vec3 R = reflect(-V, n);
    vec3 envF = f0 + (max(vec3(1.0 - roughness), f0) - f0) * pow(1.0 - NoV, 5.0);
    ambient += skyReflection(R) * envF * (1.0 - roughness) * (1.0 - roughness) * ao * mix(0.4, 1.0, shadow);
    // rim sheen for fur and wool against the sky
    ambient += sheen * pow(1.0 - NoV, 4.0) * u_skyAmbient * albedo * 0.8;
    color += ambient;

    for (int i = 0; i < kMaxLights; ++i) {
        if (i >= u_lightCount) break;
        vec3 toLight = u_lightPosRadius[i].xyz - v_worldPos;
        float dist = length(toLight);
        float falloff = clamp(1.0 - dist / u_lightPosRadius[i].w, 0.0, 1.0);
        falloff *= falloff;
        vec3 l = toLight / max(dist, 1e-3);
        color += u_lightColor[i] * falloff * diffuseColor * (max(dot(n, l), 0.0) * 0.85 + 0.15);
    }
    color += albedo * v_color.a * u_emissiveScale;
    o_color = vec4(applyFog(max(color, vec3(0.0)), v_worldPos), 1.0);
}
#endif
