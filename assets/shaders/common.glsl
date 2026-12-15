// Shared frame uniforms and lighting for every scene shader.

uniform mat4 u_viewProj;
uniform mat4 u_view;
uniform vec3 u_cameraPos;
uniform float u_time;

uniform vec3 u_sunDir;        // toward the key light (sun, or moon at night)
uniform vec3 u_sunColor;      // linear radiance
uniform vec3 u_skyAmbient;    // irradiance from the sky dome
uniform vec3 u_groundAmbient; // bounce light from the ground
uniform vec3 u_fogColor;      // horizon colour away from the sun
uniform vec3 u_fogSunColor;   // horizon colour toward the sun
uniform float u_fogDensity;
uniform float u_night;
uniform vec2 u_wind;          // direction * strength

// Cascaded shadow maps: three cascades in a 2x2 atlas.
uniform sampler2DShadow u_shadowMap;
uniform mat4 u_cascadeViewProj[3];
uniform vec3 u_cascadeSplits;  // view-space far distance of each cascade
uniform float u_shadowTexel;   // 1 / atlas size

const float PI = 3.14159265;

float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

vec2 hash22(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.xx + p3.yz) * p3.zy);
}

float vnoise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash12(i), hash12(i + vec2(1, 0)), u.x), mix(hash12(i + vec2(0, 1)), hash12(i + vec2(1, 1)), u.x), u.y);
}

float fbm3(vec2 p) {
    return 0.5 * vnoise(p) + 0.25 * vnoise(p * 2.03 + 7.1) + 0.125 * vnoise(p * 4.07 + 3.3);
}

// ---- shadows ---------------------------------------------------------------------------
const vec2 kPoisson[8] = vec2[8](vec2(-0.613, 0.617), vec2(0.170, -0.040), vec2(-0.299, -0.792), vec2(0.645, 0.493),
                                 vec2(-0.651, -0.102), vec2(0.421, -0.588), vec2(-0.072, 0.371), vec2(0.886, -0.083));

float sampleCascade(int c, vec3 worldPos, float radius, float rot) {
    vec4 lp = u_cascadeViewProj[c] * vec4(worldPos, 1.0);
    vec3 p = lp.xyz / lp.w * 0.5 + 0.5;
    if (p.x <= 0.002 || p.x >= 0.998 || p.y <= 0.002 || p.y >= 0.998 || p.z >= 1.0) return -1.0;
    vec2 tile = vec2(float(c - (c / 2) * 2), float(c / 2)) * 0.5;
    float bias = 0.0006 * float(c + 1);
    float sum = 0.0;
    float cs = cos(rot), sn = sin(rot);
    for (int i = 0; i < 8; ++i) {
        vec2 o = kPoisson[i];
        o = vec2(o.x * cs - o.y * sn, o.x * sn + o.y * cs) * radius * u_shadowTexel;
        vec2 uv = clamp(p.xy * 0.5 + o, vec2(0.001), vec2(0.499)) + tile;
        sum += texture(u_shadowMap, vec3(uv, p.z - bias));
    }
    return sum / 8.0;
}

float shadowFactor(vec3 worldPos, vec3 normal) {
    float viewDepth = -(u_view * vec4(worldPos, 1.0)).z;
    if (viewDepth > u_cascadeSplits.z) return 1.0;
    vec3 offsetPos = worldPos + normal * (0.02 + 0.03 * viewDepth / u_cascadeSplits.x);
#ifdef FRAGMENT_STAGE
    float rot = hash12(gl_FragCoord.xy) * 6.2831;
#else
    float rot = hash12(worldPos.xz * 37.0) * 6.2831;
#endif
    int c = viewDepth < u_cascadeSplits.x ? 0 : (viewDepth < u_cascadeSplits.y ? 1 : 2);
    float s = sampleCascade(c, offsetPos, c == 0 ? 2.2 : 1.6, rot);
    if (s < 0.0) return 1.0;
    // blend toward the next cascade near the split
    float split = c == 0 ? u_cascadeSplits.x : (c == 1 ? u_cascadeSplits.y : u_cascadeSplits.z);
    float edge = smoothstep(split * 0.85, split, viewDepth);
    if (edge > 0.0 && c < 2) {
        float s2 = sampleCascade(c + 1, offsetPos, 1.6, rot);
        if (s2 >= 0.0) s = mix(s, s2, edge);
    } else if (c == 2) {
        s = mix(s, 1.0, edge);
    }
    return s;
}

// ---- lighting --------------------------------------------------------------------------
float D_GGX(float NoH, float a) {
    float a2 = a * a;
    float f = (NoH * a2 - NoH) * NoH + 1.0;
    return a2 / (PI * f * f + 1e-6);
}

float V_SmithGGX(float NoV, float NoL, float a) {
    float a2 = a * a;
    float gv = NoL * sqrt(NoV * NoV * (1.0 - a2) + a2);
    float gl = NoV * sqrt(NoL * NoL * (1.0 - a2) + a2);
    return 0.5 / (gv + gl + 1e-5);
}

vec3 F_Schlick(vec3 f0, float VoH) {
    return f0 + (1.0 - f0) * pow(1.0 - VoH, 5.0);
}

// Charlie sheen distribution (velvet / short hair coat)
float D_Charlie(float NoH, float roughness) {
    float inv = 1.0 / max(roughness, 0.05);
    float sin2h = max(1.0 - NoH * NoH, 0.0078125);
    return (2.0 + inv) * pow(sin2h, inv * 0.5) / (2.0 * PI);
}

vec3 ambientLight(vec3 n) {
    return mix(u_groundAmbient, u_skyAmbient, n.y * 0.5 + 0.5);
}

/// Sky radiance seen in a reflection direction (cheap approximation of the sky shader).
vec3 skyReflection(vec3 r) {
    float up = clamp(r.y, 0.0, 1.0);
    vec3 horizon = mix(u_fogColor, u_fogSunColor, pow(max(dot(normalize(vec3(r.x, 0.0, r.z) + 1e-4), normalize(vec3(u_sunDir.x, 0.0, u_sunDir.z) + 1e-4)), 0.0), 4.0));
    vec3 c = mix(horizon, u_skyAmbient * 1.6, pow(up, 0.6));
    c += u_sunColor * pow(max(dot(r, u_sunDir), 0.0), 600.0) * 30.0 * (1.0 - u_night);
    return r.y < 0.0 ? u_groundAmbient : c;
}

/// Aerial perspective: exponential height fog that glows toward the sun.
vec3 applyFog(vec3 color, vec3 worldPos) {
    vec3 v = worldPos - u_cameraPos;
    float dist = length(v);
    vec3 dir = v / max(dist, 1e-3);
    // Height fog thinning above the valley floor. The density is taken at the ray's middle
    // height (clamped to the floor), which stays stable when looking down into a basin instead
    // of blowing up the way the exact exponential integral does.
    const float kFloor = 4.0;
    const float kFalloff = 0.028;
    float midH = max(0.5 * (u_cameraPos.y + worldPos.y) - kFloor, 0.0);
    float lowH = max(min(u_cameraPos.y, worldPos.y) - kFloor, 0.0);
    float density = u_fogDensity * mix(exp(-kFalloff * midH), exp(-kFalloff * lowH), 0.3);
    float f = 1.0 - exp(-density * dist);
    float sunAmt = pow(max(dot(dir, u_sunDir), 0.0), 6.0);
    vec3 fogCol = mix(u_fogColor, u_fogSunColor, sunAmt);
    return mix(color, fogCol, clamp(f, 0.0, 1.0));
}
