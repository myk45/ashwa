#version 330 core
// GPU grass: each instance is a tuft whose root is derived from gl_InstanceID within a
// block of a camera-centred ring. Height comes from the edible grass map, so eaten grass
// is short; blades bend with wind gusts and away from hooves.
#include "common.glsl"
#include "terrain.glsl"

layout(location = 0) in vec3 a_position;  // x: -0.5..0.5 across the blade, y: t (0 root .. 1 tip)
layout(location = 2) in vec4 a_color;     // rg: offset in tuft, b: yaw, a: random
layout(location = 3) in vec2 a_uv;        // x: width scale, y: t

uniform vec2 u_blockOrigin;
uniform float u_spacing;
uniform int u_blockDim;
uniform vec2 u_ringCenter;
uniform float u_innerHalf;
uniform float u_outerHalf;
uniform float u_bladeHeight;
uniform float u_bladeWidth;
uniform sampler2D u_biome;
uniform sampler2D u_grass;
const int kMaxInteractors = 12;
uniform int u_interactorCount;
uniform vec4 u_interactors[kMaxInteractors];  // xz, radius, strength

out vec3 v_worldPos;
out vec3 v_normal;
out vec3 v_color;
out vec3 v_rootColor;
out float v_t;
out float v_ao;
out float v_flower;
out vec3 v_flowerColor;

void cull() { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); }

void main() {
    int id = gl_InstanceID;
    vec2 cell = vec2(float(id - (id / u_blockDim) * u_blockDim), float(id / u_blockDim));
    vec2 cellPos = u_blockOrigin + (cell + 0.5) * u_spacing;
    vec2 root = cellPos + (hash22(cellPos * 1.37) - 0.5) * u_spacing;
    vec2 d = abs(root - u_ringCenter);
    float cheb = max(d.x, d.y);
    if (cheb < u_innerHalf || cheb > u_outerHalf) { cull(); return; }

    vec2 uv = worldToUv(root);
    vec4 biome = texture(u_biome, uv);
    float edible = texture(u_grass, uv).r;
    float rnd = hash12(root * 3.71);
    Meadow meadow = meadowAt(root, biome.b);
    if (rnd > biome.r * 1.25 * mix(0.55, 1.0, meadow.density) || edible < 0.03) { cull(); return; }
    // trails stay clean, with a frayed edge rather than tufts in the middle
    if (biome.a > 0.3 + 0.25 * rnd) { cull(); return; }

    float bladeRnd = a_color.a;
    vec2 off = (a_color.rg - 0.5) * u_spacing * 1.1;
    vec2 base = root + off;
    float ringFade = 1.0 - smoothstep(u_outerHalf * 0.86, u_outerHalf, cheb);
    float height = u_bladeHeight * meadow.height * (0.6 + 0.55 * fract(rnd * 7.3 + bladeRnd)) * edible * (0.55 + 0.45 * biome.r);
    height *= 1.0 - 0.45 * smoothstep(0.1, 0.4, biome.a);  // trampled near trails
    height *= mix(0.7, 1.0, ringFade);
    float t = a_position.y;

    float yaw = (a_color.b + rnd) * 6.2831853;
    vec2 face = vec2(cos(yaw), sin(yaw));
    vec2 side = vec2(-face.y, face.x);

    // bending: a resting lean, wind gusts rolling across the field, and pushes
    vec2 bend = face * (0.06 + 0.2 * bladeRnd) * height;
    float windStrength = length(u_wind);
    vec2 windDir = windStrength > 0.0 ? u_wind / windStrength : vec2(1.0, 0.0);
    float gust = vnoise(base * 0.06 - windDir * u_time * 0.9) * 0.8 + vnoise(base * 0.21 - windDir * u_time * 2.3) * 0.35;
    bend += windDir * windStrength * (0.05 + 0.6 * gust) * height * 0.75;
    bend += side * sin(u_time * 2.7 + bladeRnd * 17.0 + base.x) * 0.04 * height * (0.4 + windStrength);
    float flatten = 0.0;
    for (int i = 0; i < kMaxInteractors; ++i) {
        if (i >= u_interactorCount) break;
        vec2 dv = base - u_interactors[i].xy;
        float dist = length(dv);
        float r = u_interactors[i].z;
        if (dist < r) {
            float k = (1.0 - dist / r) * u_interactors[i].w;
            bend += (dv / max(dist, 1e-3)) * k * height * 1.6;
            flatten = max(flatten, k);
        }
    }
    float bl = length(bend);
    float maxBend = height * 0.95;
    if (bl > maxBend) bend *= maxBend / bl;
    bl = min(bl, maxBend);
    float upH = sqrt(max(height * height - bl * bl * 0.6, height * height * 0.1)) * (1.0 - 0.6 * flatten);

    float width = u_bladeWidth * a_uv.x * (1.0 - 0.82 * t) * (0.7 + 0.6 * bladeRnd);
    vec2 xz = base + side * a_position.x * width + bend * t * t;
    float y = terrainHeight(root) + upH * t;
    v_worldPos = vec3(xz.x, y, xz.y);

    vec3 tangentUp = normalize(vec3(bend.x * 2.0 * t, upH, bend.y * 2.0 * t));
    vec3 n = normalize(cross(vec3(side.x, 0.0, side.y), tangentUp));
    // round the blade across its width so it catches light like a real (folded) leaf
    n = normalize(n + vec3(side.x, 0.0, side.y) * a_position.x * 1.4);
    v_normal = normalize(mix(n, vec3(0.0, 1.0, 0.0), 0.25));
    v_t = t;

    // colour: the meadow's field-scale drift, plus a little per-tuft and per-blade jitter
    vec3 tip = meadow.tip * (0.82 + 0.36 * fract(rnd * 13.1 + bladeRnd * 3.0));
    tip *= vec3(1.0 + 0.12 * (bladeRnd - 0.5), 1.0, 1.0 - 0.2 * (bladeRnd - 0.5));
    // a few dead, straw-coloured blades in every tuft
    if (fract(bladeRnd * 47.3) < 0.08 + 0.25 * biome.b) tip = mix(tip, vec3(0.42, 0.36, 0.17), 0.75);
    // freshly regrown (short) grass is a brighter green
    tip = mix(vec3(0.13, 0.30, 0.04), tip, smoothstep(0.2, 0.8, edible));
    v_color = tip;
    v_rootColor = meadow.root;
    // stems deep in a dense clump get less sky
    v_ao = mix(1.0, 0.55, meadow.density * biome.r);
    float flowerPick = fract(bladeRnd * 31.7 + rnd * 7.0);
    v_flower = (flowerPick < biome.g * 0.55 && a_color.g > 0.4) ? 1.0 : 0.0;
    float hue = fract(rnd * 3.7 + bladeRnd);
    v_flowerColor = hue < 0.35 ? vec3(0.95, 0.93, 0.85) : (hue < 0.6 ? vec3(1.0, 0.78, 0.12) : (hue < 0.8 ? vec3(0.62, 0.35, 0.9) : vec3(0.95, 0.42, 0.55)));
    gl_Position = u_viewProj * vec4(v_worldPos, 1.0);
}
