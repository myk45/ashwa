#include "game/Atmosphere.h"

#include <algorithm>
#include <cmath>

#include "core/MathUtil.h"

namespace ashwa {
namespace {

constexpr float kEarthR = 6360e3f;
constexpr float kAtmoR = 6420e3f;
const glm::vec3 kBetaR{5.5e-6f, 13.0e-6f, 22.4e-6f};
constexpr float kBetaM = 21e-6f;
constexpr float kHr = 7994.0f;
constexpr float kHm = 1200.0f;
constexpr float kSunIntensity = 20.0f;
constexpr float kSkyScale = 0.55f;   // sky radiance -> scene units (matches u_skyExposure)

glm::vec2 raySphere(const glm::vec3& ro, const glm::vec3& rd, float r) {
    const float b = glm::dot(ro, rd);
    const float c = glm::dot(ro, ro) - r * r;
    float d = b * b - c;
    if (d < 0.0f) return {1e9f, -1e9f};
    d = std::sqrt(d);
    return {-b - d, -b + d};
}

float smoothstep(float e0, float e1, float x) {
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

}  // namespace

glm::vec3 skyRadiance(const glm::vec3& dirIn, const glm::vec3& sunDir, float sunIntensity, int steps) {
    glm::vec3 dir = dirIn;
    dir.y = std::max(dir.y, 0.0f) + 0.0005f;
    dir = glm::normalize(dir);
    const glm::vec3 ro{0.0f, kEarthR + 50.0f, 0.0f};
    const float tMax = raySphere(ro, dir, kAtmoR).y;
    const float segment = tMax / static_cast<float>(steps);
    const float mu = glm::dot(dir, sunDir);
    const float phaseR = 3.0f / (16.0f * kPi) * (1.0f + mu * mu);
    const float g = 0.76f;
    const float phaseM = 3.0f / (8.0f * kPi) * ((1.0f - g * g) * (1.0f + mu * mu)) /
                         ((2.0f + g * g) * std::pow(1.0f + g * g - 2.0f * g * mu, 1.5f));
    glm::vec3 sumR(0.0f), sumM(0.0f);
    float odR = 0.0f, odM = 0.0f;
    for (int i = 0; i < steps; ++i) {
        const glm::vec3 p = ro + dir * (segment * (static_cast<float>(i) + 0.5f));
        const float h = glm::length(p) - kEarthR;
        const float hr = std::exp(-h / kHr) * segment;
        const float hm = std::exp(-h / kHm) * segment;
        odR += hr;
        odM += hm;
        const float lt = raySphere(p, sunDir, kAtmoR).y;
        const float ls = lt / 4.0f;
        float lodR = 0.0f, lodM = 0.0f;
        bool lit = true;
        for (int j = 0; j < 4; ++j) {
            const glm::vec3 q = p + sunDir * (ls * (static_cast<float>(j) + 0.5f));
            const float lh = glm::length(q) - kEarthR;
            if (lh < 0.0f) {
                lit = false;
                break;
            }
            lodR += std::exp(-lh / kHr) * ls;
            lodM += std::exp(-lh / kHm) * ls;
        }
        if (lit) {
            const glm::vec3 tau = kBetaR * (odR + lodR) + glm::vec3(kBetaM * 1.1f * (odM + lodM));
            const glm::vec3 att = glm::exp(-tau);
            sumR += att * hr;
            sumM += att * hm;
        }
    }
    return sunIntensity * (sumR * kBetaR * phaseR + sumM * kBetaM * phaseM);
}

glm::vec3 sunTransmittance(const glm::vec3& sunDir) {
    const glm::vec3 ro{0.0f, kEarthR + 50.0f, 0.0f};
    glm::vec3 d = sunDir;
    d.y = std::max(d.y, -0.02f);
    d = glm::normalize(d);
    const float t = raySphere(ro, d, kAtmoR).y;
    const int steps = 16;
    const float seg = t / static_cast<float>(steps);
    float odR = 0.0f, odM = 0.0f;
    for (int i = 0; i < steps; ++i) {
        const glm::vec3 p = ro + d * (seg * (static_cast<float>(i) + 0.5f));
        const float h = std::max(glm::length(p) - kEarthR, 0.0f);
        odR += std::exp(-h / kHr) * seg;
        odM += std::exp(-h / kHm) * seg;
    }
    return glm::exp(-(kBetaR * odR + glm::vec3(kBetaM * 1.1f * odM)));
}

glm::vec3 sunDirectionAt(float hours) {
    // sunrise 6:00 in the east (+x), noon high in the south, sunset 18:00 in the west
    const float a = (hours - 6.0f) / 12.0f * kPi;
    return glm::normalize(glm::vec3(std::cos(a), std::sin(a) * 0.9f, 0.38f));
}

glm::vec3 moonDirectionAt(float hours) {
    const float a = (hours - 17.6f) / 12.0f * kPi;  // up in the east by dusk
    return glm::normalize(glm::vec3(std::cos(a), std::sin(a) * 0.8f, -0.3f));
}

Environment computeEnvironment(float hours, float time, float cloudCover, glm::vec2 wind) {
    Environment e;
    e.time = time;
    e.cloudCover = cloudCover;
    e.wind = wind;
    const glm::vec3 sun = sunDirectionAt(hours);
    const glm::vec3 moon = moonDirectionAt(hours);
    e.trueSunDirection = sun;
    e.moonDirection = moon;
    e.sunIntensity = kSunIntensity;
    e.skyExposure = kSkyScale;

    const float day = smoothstep(-0.10f, 0.08f, sun.y);
    e.night = 1.0f - smoothstep(-0.16f, 0.02f, sun.y);
    const float cloudDim = 1.0f - 0.55f * cloudCover;

    // sky light (sample the dome in a few directions)
    glm::vec3 zenith = skyRadiance({0.0f, 1.0f, 0.0f}, sun, kSunIntensity, 8);
    glm::vec3 ring(0.0f);
    for (int i = 0; i < 4; ++i) {
        const float a = static_cast<float>(i) * kPi * 0.5f;
        ring += skyRadiance(glm::normalize(glm::vec3(std::cos(a), 0.45f, std::sin(a))), sun, kSunIntensity, 8);
    }
    const glm::vec3 skyLight = (zenith * 0.4f + ring * 0.15f) * kSkyScale * 1.6f;
    const glm::vec3 sunAway = glm::normalize(glm::vec3(-sun.x, 0.0f, -sun.z) + glm::vec3(0.0f, 0.04f, 0.0f));
    const glm::vec3 sunToward = glm::normalize(glm::vec3(sun.x, 0.0f, sun.z) + glm::vec3(0.0f, 0.04f, 0.0f));
    glm::vec3 fogAway = skyRadiance(sunAway, sun, kSunIntensity, 10) * kSkyScale;
    glm::vec3 fogToward = skyRadiance(sunToward, sun, kSunIntensity, 10) * kSkyScale;

    const glm::vec3 trans = sunTransmittance(sun);
    glm::vec3 sunColor = trans * 3.4f * smoothstep(-0.03f, 0.06f, sun.y) * cloudDim;

    // moonlight takes over as the key light at night
    const glm::vec3 moonColor = glm::vec3(0.30f, 0.38f, 0.55f) * 0.55f * smoothstep(0.0f, 0.2f, moon.y) * (1.0f - 0.5f * cloudCover);
    const glm::vec3 nightAmbient{0.025f, 0.035f, 0.06f};
    if (sun.y > -0.02f || moon.y < 0.05f) {
        e.sunDirection = sun.y > 0.0f ? sun : glm::normalize(glm::vec3(sun.x, 0.02f, sun.z));
        e.sunColor = sunColor;
    } else {
        e.sunDirection = moon;
        e.sunColor = moonColor * e.night;
    }
    // civil twilight: the sun is gone but the whole sky still glows blue for a while
    const float twilight = smoothstep(0.05f, -0.02f, sun.y) * smoothstep(-0.22f, -0.06f, sun.y);
    const glm::vec3 twilightAmbient{0.07f, 0.085f, 0.14f};
    e.skyAmbient = skyLight * (0.75f + 0.25f * cloudDim) + nightAmbient * e.night + twilightAmbient * twilight * cloudDim;
    // overcast skies are greyer
    const float grey = (e.skyAmbient.r + e.skyAmbient.g + e.skyAmbient.b) / 3.0f;
    e.skyAmbient = glm::mix(e.skyAmbient, glm::vec3(grey), cloudCover * 0.5f);
    e.groundAmbient = e.skyAmbient * glm::vec3(0.42f, 0.38f, 0.28f) + sunColor * 0.04f;
    e.fogColor = glm::mix(fogAway, glm::vec3(grey), cloudCover * 0.4f) + nightAmbient * 0.6f * e.night;
    e.fogSunColor = glm::mix(fogToward, glm::vec3(grey), cloudCover * 0.4f) + nightAmbient * 0.6f * e.night;
    e.fogDensity = 0.0011f + 0.0012f * cloudCover + 0.0018f * smoothstep(0.25f, 0.0f, std::abs(sun.y)) * day;
    e.emissive = e.night * 1.0f + 0.4f * (1.0f - day);
    e.exposure = glm::mix(1.0f, 2.4f, e.night) * glm::mix(1.0f, 1.3f, cloudCover);
    // eye adaptation: aim for a scene brightness that is lower at night (it should feel like
    // night) but never let the valley sink to black in the hand-over from sun to moon
    const auto lum = [](glm::vec3 c) { return c.r * 0.2126f + c.g * 0.7152f + c.b * 0.0722f; };
    const float illuminance = lum(e.sunColor) * std::max(e.sunDirection.y, 0.0f) + lum(e.skyAmbient);
    const float target = glm::mix(0.9f, 0.3f, e.night);
    // while the sun is up the low light is the point (golden hour), so adapt only a little
    const float maxExposure = glm::mix(1.35f, 4.5f, smoothstep(0.06f, -0.03f, sun.y));
    e.exposure = std::max(e.exposure, std::min(target / std::max(illuminance, 1e-3f), maxExposure));
    // clear midday air barely scatters; low sun through haze gives visible shafts
    e.volumetric = 0.0022f + 0.0014f * cloudCover + 0.009f * smoothstep(0.35f, 0.02f, sun.y) * day;
    return e;
}

}  // namespace ashwa
