#version 330 core
// Ray-marched volumetric light: each view ray is stepped through the air up to the first
// surface; at every step the shadow map says whether the key light reaches that point, and
// nearby point lights add their glow. Produces light shafts through trees and lantern halos.

in vec2 v_uv;

uniform sampler2D u_depth;
uniform sampler2DShadow u_shadowMap;
uniform mat4 u_invViewProj;
uniform mat4 u_lightViewProj;
uniform vec2 u_shadowTile;  // atlas tile origin of the cascade used here
uniform vec3 u_cameraPos;
uniform vec3 u_sunDir;
uniform vec3 u_sunColor;
uniform float u_density;
uniform float u_time;

const int kMaxLights = 6;
uniform int u_lightCount;
uniform vec4 u_lightPosRadius[kMaxLights];
uniform vec3 u_lightColor[kMaxLights];

out vec4 o_color;

const int kSteps = 18;

float interleavedNoise(vec2 p) { return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715)))); }

float phaseHG(float cosTheta, float g) {
    float g2 = g * g;
    return (1.0 - g2) / (12.566 * pow(1.0 + g2 - 2.0 * g * cosTheta, 1.5));
}

void main() {
    float depth = texture(u_depth, v_uv).r;
    vec4 world = u_invViewProj * vec4(v_uv * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
    world /= world.w;
    vec3 ray = world.xyz - u_cameraPos;
    float rayLength = min(length(ray), 90.0);
    vec3 dir = normalize(ray);
    float stepLength = rayLength / float(kSteps);
    float jitter = interleavedNoise(gl_FragCoord.xy + fract(u_time) * 97.0);

    float phase = mix(0.08, phaseHG(dot(dir, u_sunDir), 0.55) * 4.0, 0.8);
    vec3 scattered = vec3(0.0);
    for (int i = 0; i < kSteps; ++i) {
        vec3 p = u_cameraPos + dir * ((float(i) + jitter) * stepLength);
        float heightFog = exp(-max(p.y - 4.0, 0.0) * 0.08);  // thickest just above the valley floor
        vec4 lp = u_lightViewProj * vec4(p, 1.0);
        vec3 s = lp.xyz / lp.w * 0.5 + 0.5;
        float lit = 1.0;
        if (s.x > 0.0 && s.x < 1.0 && s.y > 0.0 && s.y < 1.0 && s.z < 1.0) {
            lit = texture(u_shadowMap, vec3(s.xy * 0.5 + u_shadowTile, s.z - 0.002));
        }
        vec3 inScatter = u_sunColor * lit * phase;
        for (int l = 0; l < kMaxLights; ++l) {
            if (l >= u_lightCount) break;
            vec3 d = u_lightPosRadius[l].xyz - p;
            float r = u_lightPosRadius[l].w;
            inScatter += u_lightColor[l] * (0.35 / (1.0 + dot(d, d) * 1.4)) * step(dot(d, d), r * r);
        }
        scattered += inScatter * heightFog;
    }
    o_color = vec4(scattered * stepLength * u_density, 1.0);
}
