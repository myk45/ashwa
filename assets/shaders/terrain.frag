#version 330 core
#include "common.glsl"
#include "terrain.glsl"

in vec3 v_worldPos;

uniform sampler2D u_normalMap;  // RGB = normal * 0.5 + 0.5
uniform sampler2D u_biome;      // R density, G flowers, B dryness, A path
uniform sampler2D u_grass;      // R edible grass height
uniform float u_grassFar;       // distance where the grass blades end

out vec4 o_color;

#ifdef SHADOW_PASS
void main() { o_color = vec4(1.0); }
#else
void main() {
    vec2 uv = worldToUv(v_worldPos.xz);
    vec3 n = normalize(texture(u_normalMap, uv).xyz * 2.0 - 1.0);
    vec4 biome = texture(u_biome, uv);
    float grass = texture(u_grass, uv).r;
    float h = v_worldPos.y;
    float dist = length(v_worldPos - u_cameraPos);

    // detail: two octaves of noise bend the normal and vary colour
    vec2 p = v_worldPos.xz;
    float n1 = fbm3(p * 0.35);
    float n2 = vnoise(p * 3.1);
    float e = 0.15;
    vec2 grad = vec2(vnoise(p * 3.1 + vec2(e, 0.0)) - n2, vnoise(p * 3.1 + vec2(0.0, e)) - n2) / e;
    n = normalize(n + vec3(-grad.x, 0.0, -grad.y) * 0.08 * (1.0 - smoothstep(20.0, 60.0, dist)));

    float slope = 1.0 - n.y;
    float dryness = biome.b;
    Meadow meadow = meadowAt(p, dryness);
    // the ground under the blades is the colour of the stems, so gaps read as depth, not bald patches
    vec3 grassGround = meadow.root * 1.25 * (0.85 + 0.3 * n1);
    vec3 soil = vec3(0.17, 0.12, 0.075) * (0.8 + 0.4 * n2);
    vec3 pathCol = vec3(0.25, 0.19, 0.12) * (0.85 + 0.3 * n1 + 0.1 * n2);
    vec3 rock = vec3(0.30, 0.29, 0.27) * (0.7 + 0.5 * fbm3(p * 0.9 + n.xz * 3.0));
    vec3 sand = vec3(0.36, 0.30, 0.21) * (0.85 + 0.25 * n2);
    vec3 snow = vec3(0.85, 0.88, 0.92);

    // under the blades: dark short grass where it is cut, soil where eaten bare
    vec3 base = mix(soil, grassGround, smoothstep(0.05, 0.5, biome.r));
    base = mix(mix(soil * 1.1, grassGround * 0.8, 0.5), base, smoothstep(0.0, 0.6, grass));
    // far away the blades are gone: tint the ground like the tops of the grass
    float far = smoothstep(u_grassFar * 0.6, u_grassFar, dist);
    // what a sunlit field of blades averages to (tips and a little stem showing through)
    vec3 grassTop = mix(meadow.root, meadow.tip, 0.78) * 1.05;
    grassTop = mix(grassTop, vec3(0.45, 0.4, 0.38), biome.g * 0.2);
    base = mix(base, grassTop * (0.9 + 0.2 * n1), far * smoothstep(0.05, 0.5, biome.r) * smoothstep(0.0, 0.6, grass));
    base = mix(base, pathCol, smoothstep(0.25, 0.75, biome.a));
    base = mix(base, rock, smoothstep(0.32, 0.5, slope + 0.08 * (n1 - 0.5)));
    float shore = 1.0 - smoothstep(0.4, 1.3 + 0.4 * n1, h);
    base = mix(base, sand, shore);
    base = mix(base, base * vec3(0.55, 0.6, 0.55), smoothstep(0.0, -1.5, h));  // wet under water
    base = mix(base, snow, smoothstep(105.0, 125.0, h + 10.0 * n1) * smoothstep(0.6, 0.3, slope));

    vec3 L = u_sunDir;
    float NoL = max(dot(n, L), 0.0);
    float shadow = NoL > 0.0 ? shadowFactor(v_worldPos, n) : 0.0;
    vec3 V = normalize(u_cameraPos - v_worldPos);
    vec3 H = normalize(L + V);
    float spec = pow(max(dot(n, H), 0.0), 40.0) * 0.06 * (shore + 0.2);
    // soil under standing blades sits in the grass's own shade
    float under = smoothstep(0.05, 0.5, biome.r) * smoothstep(0.05, 0.6, grass) * (1.0 - far)
                * (1.0 - smoothstep(0.25, 0.75, biome.a)) * (1.0 - shore);
    float direct = mix(1.0, 0.3, under);
    float sky = mix(1.0, 0.6, under);
    vec3 color = base * (u_sunColor * NoL * shadow * direct + ambientLight(n) * (0.75 + 0.25 * n1) * sky) + u_sunColor * spec * shadow;
    o_color = vec4(applyFog(color, v_worldPos), 1.0);
}
#endif
