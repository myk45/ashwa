// Heightfield access shared by the terrain and grass shaders.
uniform sampler2D u_height;  // R32F, sampled with texelFetch (manual bilinear)
uniform float u_worldSize;
uniform int u_heightRes;

float terrainHeight(vec2 xz) {
    vec2 g = (xz + u_worldSize * 0.5) / u_worldSize * float(u_heightRes - 1);
    g = clamp(g, vec2(0.0), vec2(float(u_heightRes - 1) - 0.001));
    ivec2 i = ivec2(floor(g));
    vec2 f = g - vec2(i);
    float a = texelFetch(u_height, i, 0).r;
    float b = texelFetch(u_height, i + ivec2(1, 0), 0).r;
    float c = texelFetch(u_height, i + ivec2(0, 1), 0).r;
    float d = texelFetch(u_height, i + ivec2(1, 1), 0).r;
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

vec2 worldToUv(vec2 xz) { return (xz + u_worldSize * 0.5) / u_worldSize; }

// Field-scale meadow variation, shared by the grass blades and the ground beneath / beyond
// them so the two always agree. Large drifts of colour (deep green, fresh green, sun-bleached
// yellow-green, straw), mid-size clumps of tall and short grass, and fine density breakup.
struct Meadow {
    vec3 tip;       // colour of the upper blades
    vec3 root;      // colour down among the stems
    float height;   // multiplier on blade height
    float density;  // 0..1 chance a tuft grows here
};

Meadow meadowAt(vec2 xz, float dryness) {
    float big = vnoise(xz * 0.016 + vec2(3.1, 7.7));
    float mid = vnoise(xz * 0.075 + vec2(13.1, 2.3));
    float fine = vnoise(xz * 0.33 + vec2(7.7, 5.9));
    float dry = clamp(dryness + (big - 0.5) * 0.45 + (fine - 0.5) * 0.12, 0.0, 1.0);
    vec3 deep = vec3(0.045, 0.115, 0.025);
    vec3 fresh = vec3(0.105, 0.215, 0.035);
    vec3 sunny = vec3(0.21, 0.27, 0.055);
    vec3 straw = vec3(0.40, 0.33, 0.13);
    vec3 c = mix(deep, fresh, smoothstep(0.25, 0.75, mid * 0.7 + big * 0.3));
    c = mix(c, sunny, smoothstep(0.5, 0.9, big) * 0.75);
    c = mix(c, straw, smoothstep(0.4, 0.95, dry));
    Meadow m;
    m.tip = c;
    m.root = c * vec3(0.32, 0.4, 0.3);
    m.height = mix(0.55, 1.35, smoothstep(0.2, 0.85, mid * 0.65 + fine * 0.35));
    m.density = smoothstep(0.05, 0.55, fine * 0.55 + mid * 0.45);
    return m;
}
