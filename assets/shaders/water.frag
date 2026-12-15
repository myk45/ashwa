#version 330 core
// Lake surface: animated normals, screen-space ray-traced reflections, refraction with
// depth absorption, sun glints and shoreline foam.
#include "common.glsl"

in vec3 v_worldPos;

uniform sampler2D u_sceneColor;
uniform sampler2D u_sceneDepth;
uniform mat4 u_proj;
uniform mat4 u_invProj;
uniform vec2 u_resolution;
uniform int u_ssr;

out vec4 o_color;

vec3 viewPosFromDepth(vec2 uv, float depth) {
    vec4 p = u_invProj * vec4(uv * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
    return p.xyz / p.w;
}

vec2 waveGrad(vec2 p) {
    vec2 g = vec2(0.0);
    float a = 1.0, f = 0.35;
    vec2 dirs[4] = vec2[4](vec2(1.0, 0.3), vec2(-0.4, 1.0), vec2(0.7, -0.8), vec2(-1.0, -0.2));
    for (int i = 0; i < 4; ++i) {
        vec2 d = normalize(dirs[i]);
        float ph = dot(p, d) * f + u_time * (1.2 + 0.4 * float(i));
        g += d * cos(ph) * a * f;
        a *= 0.55;
        f *= 1.9;
    }
    // fine ripples
    float e = 0.05;
    vec2 q = p * 2.5 + u_time * vec2(0.3, 0.2);
    float n0 = vnoise(q);
    g += vec2(vnoise(q + vec2(e, 0.0)) - n0, vnoise(q + vec2(0.0, e)) - n0) / e * 0.12;
    return g * 0.06;
}

void main() {
    vec2 screenUv = gl_FragCoord.xy / u_resolution;
    vec2 g = waveGrad(v_worldPos.xz);
    vec3 n = normalize(vec3(-g.x, 1.0, -g.y));
    vec3 V = normalize(u_cameraPos - v_worldPos);

    float sceneDepth = texture(u_sceneDepth, screenUv).r;
    vec3 sceneView = viewPosFromDepth(screenUv, sceneDepth);
    vec3 waterView = (u_view * vec4(v_worldPos, 1.0)).xyz;
    float depth = max(waterView.z - sceneView.z, 0.0);  // view-space distance through the water
    float depthVert = depth * max(V.y, 0.15);

    // refraction
    vec2 refrUv = clamp(screenUv + n.xz * 0.04 * smoothstep(0.0, 1.0, depth), vec2(0.001), vec2(0.999));
    if (texture(u_sceneDepth, refrUv).r < gl_FragCoord.z) refrUv = screenUv;
    vec3 under = texture(u_sceneColor, refrUv).rgb;
    vec3 absorb = exp(-vec3(0.45, 0.12, 0.09) * depthVert * 1.3);
    vec3 deep = vec3(0.012, 0.035, 0.04) * (u_skyAmbient + u_sunColor * 0.15);
    vec3 refracted = mix(deep, under * absorb, exp(-depthVert * 0.35));

    // reflection: march the reflected ray through the depth buffer
    vec3 R = reflect(-V, n);
    vec3 reflection = skyReflection(R);
    if (u_ssr == 1) {
        vec3 rv = normalize((u_view * vec4(R, 0.0)).xyz);
        vec3 p = waterView;
        float stepLen = 0.6;
        for (int i = 0; i < 28; ++i) {
            p += rv * stepLen;
            stepLen *= 1.18;
            vec4 clip = u_proj * vec4(p, 1.0);
            vec2 uv = clip.xy / clip.w * 0.5 + 0.5;
            if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0 || p.z > 0.0) break;
            float d = texture(u_sceneDepth, uv).r;
            if (d >= 0.99999) continue;
            vec3 hit = viewPosFromDepth(uv, d);
            float diff = hit.z - p.z;
            if (diff > 0.0 && diff < stepLen * 2.5) {
                vec2 edge = smoothstep(vec2(0.0), vec2(0.08), uv) * smoothstep(vec2(1.0), vec2(0.92), uv);
                reflection = mix(reflection, texture(u_sceneColor, uv).rgb, edge.x * edge.y);
                break;
            }
        }
    }
    float NoV = max(dot(n, V), 0.0);
    float fresnel = 0.02 + 0.98 * pow(1.0 - NoV, 5.0);
    vec3 color = mix(refracted, reflection, fresnel);
    vec3 H = normalize(u_sunDir + V);
    float shadow = shadowFactor(v_worldPos, vec3(0.0, 1.0, 0.0));
    color += u_sunColor * pow(max(dot(n, H), 0.0), 700.0) * 18.0 * shadow;
    // shoreline foam
    float foam = smoothstep(0.35, 0.0, depthVert) * (0.5 + 0.5 * vnoise(v_worldPos.xz * 3.0 + u_time * 0.5));
    color = mix(color, (u_sunColor * 0.6 + u_skyAmbient) * 0.8, foam * 0.6);
    // fade into the shore
    color = mix(under, color, smoothstep(0.0, 0.06, depthVert));
    o_color = vec4(applyFog(color, v_worldPos), 1.0);
}
