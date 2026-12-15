#version 330 core
// Physically based sky, sun and moon discs, stars and a drifting cloud layer.
#include "common.glsl"
#include "atmosphere.glsl"

in vec2 v_uv;

uniform mat4 u_invViewProj;
uniform vec3 u_trueSunDir;    // the real sun (may be below the horizon)
uniform vec3 u_moonDir;
uniform float u_sunIntensity;
uniform float u_cloudCover;
uniform float u_skyExposure;
uniform int u_skySteps;

out vec4 o_color;

float cloudDensity(vec2 p) {
    float n = 0.0, a = 0.55;
    for (int i = 0; i < 5; ++i) {
        n += vnoise(p) * a;
        p = p * 2.07 + vec2(13.7, 7.1);
        a *= 0.5;
    }
    float threshold = mix(0.66, 0.32, u_cloudCover);
    return smoothstep(threshold, threshold + 0.22, n);
}

void main() {
    vec4 farPoint = u_invViewProj * vec4(v_uv * 2.0 - 1.0, 1.0, 1.0);
    vec3 dir = normalize(farPoint.xyz / farPoint.w - u_cameraPos);
    vec3 skyDir = dir;
    // single scattering darkens badly right at the horizon (very long, dense paths), so
    // never sample below a few degrees up; the band below blends into the fog colour
    skyDir.y = max(skyDir.y, 0.0) * 0.96 + 0.04;
    skyDir = normalize(skyDir);

    vec3 color = atmosphere(skyDir, u_trueSunDir, u_sunIntensity, u_skySteps, 4) * u_skyExposure;
    // below the horizon: fade to the ground haze colour
    color = mix(color, u_fogColor, smoothstep(0.06, -0.04, dir.y));

    float sunDot = dot(dir, u_trueSunDir);
    float sunDisc = smoothstep(0.99955, 0.99975, sunDot);
    vec3 sunTrans = u_sunColor / max(max(u_sunColor.r, max(u_sunColor.g, u_sunColor.b)), 1e-3);
    color += sunTrans * sunDisc * 60.0 * (1.0 - u_night) * step(0.0, dir.y);

    // night: stars and the moon
    if (u_night > 0.0 && dir.y > 0.0) {
        vec3 cell = floor(dir * 260.0);
        float h = hash12(cell.xy + cell.z * 17.13);
        float star = step(0.9972, h) * (0.6 + 0.4 * sin(u_time * 2.0 + h * 500.0));
        color += vec3(0.9, 0.95, 1.0) * star * 2.0 * u_night * smoothstep(0.0, 0.2, dir.y);
        float moon = smoothstep(0.99925, 0.9995, dot(dir, u_moonDir));
        float craters = 0.8 + 0.2 * vnoise(dir.xz * 900.0);
        color += vec3(2.2, 2.3, 2.5) * moon * craters * u_night;
        color += vec3(0.04, 0.05, 0.09) * pow(max(dot(dir, u_moonDir), 0.0), 40.0) * u_night;
        color += vec3(0.004, 0.006, 0.014) * u_night;
    }

    // clouds on a plane ~1.5 km up
    if (dir.y > 0.01) {
        vec2 p = dir.xz / (dir.y + 0.08) * 1.7 + u_wind * u_time * 0.004 + vec2(u_time * 0.003, 0.0);
        float d = cloudDensity(p);
        if (d > 0.001) {
            vec2 toSun = normalize(u_trueSunDir.xz + 1e-4) * 0.08;
            float shade = cloudDensity(p + toSun) * 0.6 + cloudDensity(p + toSun * 2.0) * 0.4;
            vec3 lightCol = u_sunColor * (1.0 - u_night * 0.85) + vec3(0.15, 0.18, 0.28) * u_night;
            vec3 lit = lightCol * mix(1.15, 0.45, shade) * 0.55 + u_skyAmbient * 0.9;
            float silver = pow(max(sunDot, 0.0), 8.0) * (1.0 - d) * 2.0;
            lit += u_sunColor * silver * 0.6 * (1.0 - u_night);
            float horizonFade = smoothstep(0.01, 0.18, dir.y);
            color = mix(color, lit, d * horizonFade * 0.92);
        }
    }
    o_color = vec4(max(color, vec3(0.0)), 1.0);
}
