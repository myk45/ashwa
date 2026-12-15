// Single-scattering Rayleigh + Mie sky (after Nishita), shared by the sky and its cheap
// approximations. Mirrored in src/game/Atmosphere.cpp for CPU-side light colours.
const float kEarthR = 6360e3;
const float kAtmoR = 6420e3;
const vec3 kBetaR = vec3(5.5e-6, 13.0e-6, 22.4e-6);
const float kBetaM = 21e-6;
const float kHr = 7994.0;
const float kHm = 1200.0;

vec2 raySphere(vec3 ro, vec3 rd, float r) {
    float b = dot(ro, rd);
    float c = dot(ro, ro) - r * r;
    float d = b * b - c;
    if (d < 0.0) return vec2(1e9, -1e9);
    d = sqrt(d);
    return vec2(-b - d, -b + d);
}

vec3 atmosphere(vec3 dir, vec3 sunDir, float sunIntensity, int steps, int lightSteps) {
    vec3 ro = vec3(0.0, kEarthR + 50.0, 0.0);
    vec2 t = raySphere(ro, dir, kAtmoR);
    float tMax = t.y;
    vec2 g = raySphere(ro, dir, kEarthR);
    if (g.x > 0.0) tMax = min(tMax, g.x);
    float segment = tMax / float(steps);
    float mu = dot(dir, sunDir);
    float phaseR = 3.0 / (16.0 * 3.14159) * (1.0 + mu * mu);
    float gm = 0.76;
    float phaseM = 3.0 / (8.0 * 3.14159) * ((1.0 - gm * gm) * (1.0 + mu * mu)) / ((2.0 + gm * gm) * pow(1.0 + gm * gm - 2.0 * gm * mu, 1.5));
    vec3 sumR = vec3(0.0), sumM = vec3(0.0);
    float odR = 0.0, odM = 0.0;
    for (int i = 0; i < 16; ++i) {
        if (i >= steps) break;
        vec3 p = ro + dir * (segment * (float(i) + 0.5));
        float h = length(p) - kEarthR;
        float hr = exp(-h / kHr) * segment;
        float hm = exp(-h / kHm) * segment;
        odR += hr;
        odM += hm;
        float lt = raySphere(p, sunDir, kAtmoR).y;
        float ls = lt / float(lightSteps);
        float lodR = 0.0, lodM = 0.0;
        bool lit = true;
        for (int j = 0; j < 8; ++j) {
            if (j >= lightSteps) break;
            vec3 q = p + sunDir * (ls * (float(j) + 0.5));
            float lh = length(q) - kEarthR;
            if (lh < 0.0) { lit = false; break; }
            lodR += exp(-lh / kHr) * ls;
            lodM += exp(-lh / kHm) * ls;
        }
        if (lit) {
            vec3 tau = kBetaR * (odR + lodR) + kBetaM * 1.1 * (odM + lodM);
            vec3 att = exp(-tau);
            sumR += att * hr;
            sumM += att * hm;
        }
    }
    return sunIntensity * (sumR * kBetaR * phaseR + sumM * kBetaM * phaseM);
}
