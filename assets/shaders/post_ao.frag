#version 330 core
// Ray-marched ambient occlusion: for several screen-space directions, march a short ray
// across the depth buffer and track the highest horizon it meets (HBAO-style).

in vec2 v_uv;

uniform sampler2D u_depth;
uniform mat4 u_proj;
uniform mat4 u_invProj;
uniform vec2 u_resolution;
uniform float u_time;

out vec4 o_color;

const int kDirections = 6;
const int kSteps = 4;
const float kRadius = 1.4;  // metres

vec3 viewPos(vec2 uv) {
    float d = texture(u_depth, uv).r;
    vec4 p = u_invProj * vec4(uv * 2.0 - 1.0, d * 2.0 - 1.0, 1.0);
    return p.xyz / p.w;
}

float interleavedNoise(vec2 p) { return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715)))); }

void main() {
    float depth = texture(u_depth, v_uv).r;
    if (depth >= 1.0) {
        o_color = vec4(1.0);
        return;
    }
    vec3 p = viewPos(v_uv);
    vec3 n = normalize(cross(dFdx(p), dFdy(p)));
    if (dot(n, p) > 0.0) n = -n;

    // Project the world-space radius to a screen-space length.
    float radiusUv = kRadius * u_proj[1][1] / max(-p.z, 0.1) * 0.5;
    radiusUv = min(radiusUv, 0.12);
    float noise = interleavedNoise(gl_FragCoord.xy + u_time * 60.0);
    float occlusion = 0.0;
    for (int i = 0; i < kDirections; ++i) {
        float angle = (float(i) + noise) * (6.2831853 / float(kDirections));
        vec2 dir = vec2(cos(angle), sin(angle)) * vec2(u_resolution.y / u_resolution.x, 1.0);
        float horizon = 0.0;
        for (int s = 1; s <= kSteps; ++s) {
            float t = (float(s) - 0.5 + noise * 0.5) / float(kSteps);
            vec2 uv = v_uv + dir * radiusUv * t;
            vec3 q = viewPos(uv);
            vec3 v = q - p;
            float dist = length(v);
            float falloff = 1.0 - clamp(dist / kRadius, 0.0, 1.0);
            horizon = max(horizon, (dot(n, v / max(dist, 1e-3)) - 0.12) * falloff);
        }
        occlusion += horizon;
    }
    float ao = clamp(1.0 - occlusion / float(kDirections) * 1.6, 0.0, 1.0);
    o_color = vec4(ao, ao, ao, 1.0);
}
