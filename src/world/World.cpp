#include "world/World.h"

#include <algorithm>
#include <cmath>

#include "core/MathUtil.h"
#include "core/Noise.h"
#include "core/Random.h"

namespace ashwa {
namespace {

float smoothstep(float e0, float e1, float x) {
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float ridged(float x, float z, std::uint32_t seed) {
    float sum = 0.0f, amp = 0.5f;
    for (int i = 0; i < 4; ++i) {
        const float n = 1.0f - std::abs(noise::value(x, z, seed + static_cast<std::uint32_t>(i)) * 2.0f - 1.0f);
        sum += n * n * amp;
        x *= 2.1f;
        z *= 2.1f;
        amp *= 0.5f;
    }
    return sum;
}

float segmentDistance(glm::vec2 p, glm::vec2 a, glm::vec2 b) {
    const glm::vec2 ab = b - a;
    const float t = std::clamp(glm::dot(p - a, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
    return glm::length(p - (a + ab * t));
}

/// Landmark layout. Kept here (not data files) so the world is deterministic.
struct Site {
    const char* name;
    const char* blurb;
    glm::vec2 center;
    float radius;
    float flatten;  // radius of levelled ground (0 = keep the terrain)
    float raise;    // added height (hills)
    float raiseRadius;
};

constexpr Site kSites[] = {
    {"Windmill Hill", "An old stone windmill turns slowly above the meadows.", {-330, 250}, 40, 26, 17, 150},
    {"Lotus Lake", "Still water, lotus flowers and a wooden jetty.", {260, 190}, 130, 0, 0, 0},
    {"Stone Circle", "Twelve standing stones, older than any village.", {-160, -390}, 30, 30, 4, 90},
    {"Great Banyan", "A banyan so old its roots have become a forest.", {130, -160}, 35, 30, 0, 0},
    {"Hillside Village", "Mud-walled houses, a well, and friendly villagers.", {-430, -70}, 55, 60, 0, 0},
    {"Temple Ruins", "Carved pillars of a forgotten temple.", {470, -370}, 45, 40, 6, 120},
    {"Sunflower Fields", "Rows of sunflowers, all facing the sun.", {390, 520}, 55, 55, 0, 0},
    {"Old Orchard", "Apple trees heavy with fruit. Horses love apples.", {-90, 430}, 45, 42, 0, 0},
    {"Watchtower Ridge", "A wooden tower with a view over the whole valley.", {660, 60}, 30, 16, 26, 170},
    {"Shepherd's Camp", "Tents, a campfire and a flock of sheep.", {-610, 390}, 35, 32, 0, 0},
    {"Wild Horse Valley", "A wide valley where a wild herd roams.", {110, -640}, 90, 0, -6, 260},
    {"Moonlit Pond", "A quiet pond ringed with reeds.", {-660, -460}, 70, 0, 0, 0},
};
constexpr int kLotusLake = 1, kMoonlitPond = 11;

}  // namespace

World::World(const WorldConfig& config) : config_(config) {
    terrain_ = Heightfield(config_.heightResolution, config_.size);
    addLandmarks();
    generateTerrain();
    buildTrails();
    buildBiomes();
    if (config_.props) {
        placeLandmarkProps();
        scatterProps();
    }
    buildColliderGrid();
}

void World::addLandmarks() {
    const float s = config_.size / 2048.0f;  // test worlds may be smaller
    for (const Site& site : kSites) {
        landmarks_.push_back({site.name, site.blurb, site.center * s, site.radius * s});
    }
    lakes_.push_back({kSites[kLotusLake].center * s, 112.0f * s, 6.0f});
    lakes_.push_back({kSites[kMoonlitPond].center * s, 52.0f * s, 3.5f});
    spawn_ = glm::vec2(62.0f, 14.0f) * s;  // a meadow beside the crossroads
}

void World::generateTerrain() {
    const auto seed = static_cast<std::uint32_t>(config_.seed);
    const float s = config_.size / 2048.0f;
    const auto raw = [&](float x, float z) {
        const float wx = x / s, wz = z / s;  // terrain features are authored for a 2 km world
        float h = 8.0f;
        h += 30.0f * (noise::fbm(wx / 640.0f + 11.3f, wz / 640.0f - 4.1f, 5, seed) - 0.45f);
        h += 7.0f * (noise::fbm(wx / 160.0f, wz / 160.0f, 4, seed + 17) - 0.5f);
        h += 1.4f * (noise::fbm(wx / 38.0f, wz / 38.0f, 3, seed + 31) - 0.5f);
        for (const Site& site : kSites) {
            if (site.raise == 0.0f) continue;
            const float d = glm::length(glm::vec2(wx, wz) - site.center) / site.raiseRadius;
            h += site.raise * std::exp(-d * d * 2.2f);
        }
        // soft floor: dry land stays above the water except where lakes are carved
        if (h < 3.5f) h = 3.5f - 1.2f * (1.0f - std::exp(-(3.5f - h) / 3.0f));
        // mountains around the edge of the world
        const float edge = std::max(std::abs(wx), std::abs(wz));
        const float m = smoothstep(800.0f, 1010.0f, edge);
        h += m * (75.0f + 90.0f * ridged(wx / 190.0f, wz / 190.0f, seed + 71));
        h += smoothstep(960.0f, 1024.0f, edge) * 40.0f;  // the rim always closes the horizon
        return h;
    };

    std::vector<float> siteHeight;
    for (const Site& site : kSites) siteHeight.push_back(raw(site.center.x * s, site.center.y * s));

    const int res = terrain_.resolution();
    const float spacing = terrain_.spacing();
    const float half = terrain_.halfSize();
    for (int iz = 0; iz < res; ++iz) {
        for (int ix = 0; ix < res; ++ix) {
            const float x = static_cast<float>(ix) * spacing - half;
            const float z = static_cast<float>(iz) * spacing - half;
            float h = raw(x, z);
            const glm::vec2 p(x, z);
            for (std::size_t i = 0; i < std::size(kSites); ++i) {
                const Site& site = kSites[i];
                if (site.flatten <= 0.0f) continue;
                const float d = glm::length(p - site.center * s);
                const float w = smoothstep(site.flatten * s * 1.6f, site.flatten * s * 0.8f, d);
                h = h + (siteHeight[i] - h) * w;
            }
            for (const Lake& lake : lakes_) {
                const float d = glm::length(p - lake.center) / lake.radius;
                if (d > 1.8f) continue;
                const float wobble = 0.08f * (noise::value(x * 0.03f, z * 0.03f, seed + 5) - 0.5f);
                const float dd = d + wobble;
                const float target = dd < 1.0f ? -lake.depth * (1.0f - dd * dd) - 0.25f : (dd - 1.0f) * 5.0f - 0.25f;
                const float w = smoothstep(1.8f, 1.0f, dd);
                h = h + (std::min(h, target) - h) * w;
            }
            terrain_.at(ix, iz) = h;
        }
    }
}

void World::buildTrails() {
    const float s = config_.size / 2048.0f;
    Random rng(config_.seed ^ 0x7A11);
    const glm::vec2 hub = glm::vec2(30.0f, 40.0f) * s;  // the crossroads
    const auto route = [&](glm::vec2 a, glm::vec2 b) {
        Path path;
        // trails leave the crossroads from a small clearing rather than one point
        if (glm::length(a - hub) < 1.0f) a += safeNormalize(b - a) * 9.0f;
        const float len = glm::length(b - a);
        const int steps = std::max(2, static_cast<int>(len / (8.0f * s)));
        const glm::vec2 dir = (b - a) / len;
        const glm::vec2 side{-dir.y, dir.x};
        const float phase = rng.range(0.0f, 100.0f);
        for (int i = 0; i <= steps; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(steps);
            const float bend = std::sin(t * kPi) * (noise::fbm(t * len / 140.0f + phase, phase, 3) - 0.5f) * 0.25f * len;
            glm::vec2 p = a + (b - a) * t + side * bend;
            for (const Lake& lake : lakes_) {  // walk around the water
                const glm::vec2 d = p - lake.center;
                const float r = lake.radius * 1.25f;
                if (glm::dot(d, d) < r * r) p = lake.center + safeNormalize(d) * r;
            }
            path.points.push_back(p);
        }
        trails_.push_back(std::move(path));
    };
    for (const Landmark& l : landmarks_) {
        if (l.name == "Lotus Lake" || l.name == "Moonlit Pond") {
            const Lake& lake = l.name == "Lotus Lake" ? lakes_[0] : lakes_[1];
            route(hub, lake.center + safeNormalize(hub - lake.center) * lake.radius * 1.15f);
        } else {
            route(hub, l.center);
        }
    }
    route(landmarks_[4].center, landmarks_[9].center);   // village - camp
    route(landmarks_[5].center, landmarks_[8].center);   // temple - watchtower
    route(landmarks_[2].center, landmarks_[10].center);  // stone circle - valley
    route(landmarks_[7].center, landmarks_[0].center);   // orchard - windmill

    // rasterize into the path mask and sink the trail bed a little
    paths_ = ByteMap(config_.biomeResolution, config_.size, 0);
    const float cell = config_.size / static_cast<float>(config_.biomeResolution);
    const float width = 1.8f;
    for (const Path& path : trails_) {
        for (std::size_t i = 0; i + 1 < path.points.size(); ++i) {
            const glm::vec2 a = path.points[i], b = path.points[i + 1];
            const glm::vec2 lo = glm::min(a, b) - glm::vec2(width + cell), hi = glm::max(a, b) + glm::vec2(width + cell);
            const glm::ivec2 c0 = paths_.cell(lo.x, lo.y), c1 = paths_.cell(hi.x, hi.y);
            for (int z = c0.y; z <= c1.y; ++z) {
                for (int x = c0.x; x <= c1.x; ++x) {
                    const float d = segmentDistance(paths_.cellCenter(x, z), a, b);
                    const auto v = static_cast<std::uint8_t>(255.0f * smoothstep(width + cell * 0.7f, width * 0.35f, d));
                    paths_.at(x, z) = std::max(paths_.at(x, z), v);
                }
            }
        }
    }
    const int res = terrain_.resolution();
    for (int iz = 0; iz < res; ++iz) {
        for (int ix = 0; ix < res; ++ix) {
            const float x = static_cast<float>(ix) * terrain_.spacing() - terrain_.halfSize();
            const float z = static_cast<float>(iz) * terrain_.spacing() - terrain_.halfSize();
            const float m = paths_.sample(x, z);
            if (m > 0.0f && terrain_.at(ix, iz) > 0.3f) terrain_.at(ix, iz) -= 0.12f * m;
        }
    }
}

float World::pathDistance(glm::vec2 p) const {
    float best = 1e9f;
    for (const Path& path : trails_) {
        for (std::size_t i = 0; i + 1 < path.points.size(); ++i) {
            best = std::min(best, segmentDistance(p, path.points[i], path.points[i + 1]));
        }
    }
    return best;
}

float World::landmarkClearance(glm::vec2 p) const {
    float best = 1e9f;
    for (const Landmark& l : landmarks_) best = std::min(best, glm::length(p - l.center) - l.radius);
    return best;
}

float World::forest(glm::vec2 p) const { return forestMap_.sample(p.x, p.y); }

void World::buildBiomes() {
    const int res = config_.biomeResolution;
    const auto seed = static_cast<std::uint32_t>(config_.seed);
    const float s = config_.size / 2048.0f;
    density_ = ByteMap(res, config_.size, 0);
    flowers_ = ByteMap(res, config_.size, 0);
    dryness_ = ByteMap(res, config_.size, 0);
    forestMap_ = ByteMap(res, config_.size, 0);
    for (int z = 0; z < res; ++z) {
        for (int x = 0; x < res; ++x) {
            const glm::vec2 p = density_.cellCenter(x, z);
            const glm::vec2 w = p / s;
            const float h = terrain_.height(p);
            const float slope = terrain_.slope(p.x, p.y);
            const float path = paths_.at(x, z) / 255.0f;
            const float clearance = landmarkClearance(p);
            float f = smoothstep(0.56f, 0.66f, noise::fbm(w.x / 230.0f + 3.0f, w.y / 230.0f, 4, seed + 101));
            f = std::max(f, smoothstep(40.0f, 60.0f, h) * 0.8f);              // pine forest on the slopes
            f *= smoothstep(4.0f, 30.0f, clearance) * (1.0f - path) * smoothstep(0.4f, 1.6f, h);
            float d = 1.0f - smoothstep(0.22f, 0.42f, slope);
            d *= smoothstep(0.25f, 1.3f, h);                                   // sand and shallows
            d *= 1.0f - smoothstep(55.0f, 85.0f, h);                           // bare mountain tops
            d *= 1.0f - path * 0.95f;
            d *= 1.0f - 0.35f * f;
            d *= 0.85f + 0.15f * noise::value(w.x / 6.0f, w.y / 6.0f, seed + 3);
            float fl = smoothstep(0.52f, 0.72f, noise::fbm(w.x / 85.0f + 7.0f, w.y / 85.0f, 3, seed + 55));
            fl = std::max(fl, 0.25f * smoothstep(0.6f, 0.8f, noise::value(w.x / 12.0f, w.y / 12.0f, seed + 9)));
            fl *= d * (1.0f - f);
            float dry = 0.55f * noise::fbm(w.x / 300.0f, w.y / 300.0f, 3, seed + 201) + 0.3f * smoothstep(15.0f, 60.0f, h) +
                        0.3f * path + 0.25f * smoothstep(0.15f, 0.4f, slope);
            dry -= 0.25f * smoothstep(1.5f, 0.3f, h);  // lush near water
            const auto u8 = [](float v) { return static_cast<std::uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f); };
            density_.at(x, z) = u8(d);
            flowers_.at(x, z) = u8(fl);
            dryness_.at(x, z) = u8(dry);
            forestMap_.at(x, z) = u8(f);
        }
    }
    // The edible grass starts at full height wherever grass grows.
    grass_ = ByteMap(config_.grassResolution, config_.size, 0);
    const int gres = config_.grassResolution;
    grassFull_.resize(static_cast<std::size_t>(gres) * static_cast<std::size_t>(gres));
    for (int z = 0; z < gres; ++z) {
        for (int x = 0; x < gres; ++x) {
            const glm::vec2 p = grass_.cellCenter(x, z);
            const float v = density_.sample(p.x, p.y) * (0.8f + 0.2f * noise::value(p.x * 0.4f, p.y * 0.4f, seed + 77));
            const auto b = static_cast<std::uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f);
            grass_.at(x, z) = b;
            grassFull_[static_cast<std::size_t>(z) * static_cast<std::size_t>(gres) + static_cast<std::size_t>(x)] = b;
        }
    }
}

void World::addProp(PropType t, glm::vec2 p, float yaw, float scale, bool collide) {
    float y = terrain_.height(p);
    if (t == PropType::LilyPad) y = waterLevel() + 0.02f;  // floats
    if (t == PropType::Dock) y = std::max(y, waterLevel());
    props_.push_back({t, glm::vec3(p.x, y, p.y), yaw, scale});
    const float r = propRadius(t) * scale;
    if (collide && r > 0.0f) colliders_.push_back({p, r});
}

void World::placeLandmarkProps() {
    Random rng(config_.seed ^ 0x51DE);
    const auto at = [&](int i) { return landmarks_[static_cast<std::size_t>(i)].center; };
    const auto polar = [](glm::vec2 c, float angle, float r) { return c + glm::vec2(std::cos(angle), std::sin(angle)) * r; };

    // 0 Windmill Hill
    addProp(PropType::Windmill, at(0), 0.6f, 1.0f);
    for (int i = 0; i < 4; ++i) addProp(PropType::Haystack, polar(at(0), 2.2f + 0.5f * static_cast<float>(i), 14.0f), rng.range(0, kTau), rng.range(0.9f, 1.2f));
    for (int i = 0; i < 10; ++i) addProp(PropType::Fence, polar(at(0), 3.6f + 0.17f * static_cast<float>(i), 20.0f), 3.6f + 0.17f * static_cast<float>(i), 1.0f);
    // 1 Lotus Lake: jetty toward the hub, lily pads, reeds
    {
        const Lake& lake = lakes_[0];
        const glm::vec2 dir = safeNormalize(spawn_ - lake.center);
        const glm::vec2 jetty = lake.center + dir * (lake.radius * 0.96f);
        addProp(PropType::Dock, jetty, headingOf(-dir), 1.0f, false);
        addProp(PropType::Shrine, lake.center + dir * (lake.radius + 9.0f) + glm::vec2(dir.y, -dir.x) * 12.0f, headingOf(-dir), 1.0f);
    }
    // 2 Stone Circle
    for (int i = 0; i < 12; ++i) {
        addProp(PropType::StandingStone, polar(at(2), static_cast<float>(i) / 12.0f * kTau, 15.0f),
                static_cast<float>(i) / 12.0f * kTau + kPi * 0.5f, rng.range(0.85f, 1.2f));
    }
    addProp(PropType::FlatRock, at(2), 0.3f, 1.4f);
    // 3 Great Banyan
    addProp(PropType::Banyan, at(3), 0.2f, 1.6f);
    addProp(PropType::Shrine, at(3) + glm::vec2(13.0f, 9.0f), 2.4f, 0.8f);
    addProp(PropType::PrayerFlags, at(3) + glm::vec2(-10.0f, 12.0f), 0.4f, 1.0f, false);
    // 4 Hillside Village
    for (int i = 0; i < 7; ++i) {
        const float a = static_cast<float>(i) / 7.0f * kTau + 0.3f;
        const glm::vec2 p = polar(at(4), a, 26.0f + rng.range(-3.0f, 3.0f));
        addProp(i % 3 == 0 ? PropType::Cottage : PropType::Hut, p, a + kPi + rng.range(-0.2f, 0.2f), rng.range(0.95f, 1.1f));
    }
    addProp(PropType::Well, at(4), 0.0f, 1.0f);
    addProp(PropType::Cart, at(4) + glm::vec2(9.0f, -6.0f), 1.1f, 1.0f);
    addProp(PropType::Haystack, at(4) + glm::vec2(-12.0f, 8.0f), 0.4f, 1.1f);
    addProp(PropType::Haystack, at(4) + glm::vec2(-14.0f, 11.0f), 1.4f, 0.9f);
    addProp(PropType::Signpost, at(4) + glm::vec2(40.0f, 4.0f), 1.6f, 1.0f);
    // 5 Temple Ruins
    addProp(PropType::Temple, at(5), 0.25f, 1.0f);
    for (int i = 0; i < 10; ++i) {
        const float a = static_cast<float>(i) / 10.0f * kTau;
        addProp(PropType::RuinPillar, polar(at(5), a, 20.0f), a, rng.range(0.6f, 1.05f));
    }
    addProp(PropType::RuinArch, polar(at(5), 0.25f + kPi, 28.0f), 0.25f, 1.0f);
    for (int i = 0; i < 6; ++i) addProp(PropType::Rock, polar(at(5), rng.range(0, kTau), rng.range(24.0f, 34.0f)), rng.range(0, kTau), rng.range(0.6f, 1.2f));
    // 6 Sunflower Fields: rows
    for (int r = 0; r < 16; ++r) {
        for (int c = 0; c < 26; ++c) {
            const glm::vec2 p = at(6) + glm::vec2(-48.0f + static_cast<float>(c) * 3.7f + rng.range(-0.5f, 0.5f),
                                                   -30.0f + static_cast<float>(r) * 3.8f + rng.range(-0.4f, 0.4f));
            addProp(PropType::Sunflower, p, rng.range(-0.3f, 0.3f), rng.range(0.85f, 1.15f), false);
        }
    }
    // 7 Old Orchard
    for (int r = 0; r < 5; ++r) {
        for (int c = 0; c < 6; ++c) {
            const glm::vec2 p = at(7) + glm::vec2(-24.0f + static_cast<float>(c) * 9.5f, -19.0f + static_cast<float>(r) * 9.5f) +
                                glm::vec2(rng.range(-1.0f, 1.0f), rng.range(-1.0f, 1.0f));
            addProp(PropType::AppleTree, p, rng.range(0, kTau), rng.range(0.85f, 1.1f));
        }
    }
    // 8 Watchtower Ridge
    addProp(PropType::Watchtower, at(8), 0.9f, 1.0f);
    addProp(PropType::Signpost, at(8) + glm::vec2(-9.0f, 5.0f), 2.8f, 1.0f);
    // 9 Shepherd's Camp
    addProp(PropType::Tent, at(9) + glm::vec2(7.0f, 3.0f), 3.6f, 1.0f);
    addProp(PropType::Tent, at(9) + glm::vec2(-6.0f, 7.0f), 5.2f, 0.9f);
    addProp(PropType::Campfire, at(9), 0.0f, 1.0f);
    addProp(PropType::Log, at(9) + glm::vec2(2.6f, -1.8f), 0.6f, 0.7f);
    addProp(PropType::Log, at(9) + glm::vec2(-2.4f, -1.6f), 2.4f, 0.7f);
    addProp(PropType::Haystack, at(9) + glm::vec2(-12.0f, -6.0f), 0.0f, 1.0f);
    for (int i = 0; i < 14; ++i) addProp(PropType::Fence, polar(at(9) + glm::vec2(14.0f, -14.0f), static_cast<float>(i) / 14.0f * kTau, 10.0f), static_cast<float>(i) / 14.0f * kTau + kPi * 0.5f, 1.0f);
    // 10 Wild Horse Valley: a few boulders
    for (int i = 0; i < 9; ++i) addProp(PropType::Boulder, polar(at(10), rng.range(0, kTau), rng.range(40.0f, 120.0f)), rng.range(0, kTau), rng.range(0.7f, 1.4f));
    // 11 Moonlit Pond
    addProp(PropType::Log, lakes_[1].center + glm::vec2(lakes_[1].radius + 4.0f, 3.0f), 0.3f, 1.0f);
    addProp(PropType::Dock, lakes_[1].center + glm::vec2(0.0f, -lakes_[1].radius * 0.95f), 0.0f, 0.8f, false);
    // trail signposts at the hub
    addProp(PropType::Signpost, glm::vec2(30.0f, 40.0f) * (config_.size / 2048.0f) + glm::vec2(4.0f, -3.0f), 0.7f, 1.0f);

    // lakes: reeds around the shore, lily pads on the water
    for (const Lake& lake : lakes_) {
        const int reeds = static_cast<int>(lake.radius * 1.2f);
        for (int i = 0; i < reeds; ++i) {
            const float a = rng.range(0, kTau);
            const glm::vec2 p = polar(lake.center, a, lake.radius * rng.range(0.9f, 1.02f));
            if (pathDistance(p) < 4.0f) continue;
            addProp(PropType::Reeds, p, rng.range(0, kTau), rng.range(0.7f, 1.3f), false);
        }
        const int pads = static_cast<int>(lake.radius * 2.5f);
        for (int i = 0; i < pads; ++i) {
            const float a = rng.range(0, kTau);
            const float r = lake.radius * std::sqrt(rng.range(0.25f, 0.8f));
            const glm::vec2 p = polar(lake.center, a, r);
            props_.push_back({PropType::LilyPad, glm::vec3(p.x, waterLevel() + 0.02f, p.y), rng.range(0, kTau), rng.range(0.7f, 1.4f)});
        }
    }
}

void World::scatterProps() {
    Random rng(config_.seed ^ 0x5CA7);
    const float cell = 7.0f;
    const float half = config_.size * 0.5f - 20.0f;
    const auto seed = static_cast<std::uint32_t>(config_.seed);
    for (float z = -half; z < half; z += cell) {
        for (float x = -half; x < half; x += cell) {
            const glm::vec2 p(x + rng.range(0.0f, cell), z + rng.range(0.0f, cell));
            const float h = terrain_.height(p);
            if (h < 0.6f) continue;
            const float path = paths_.sample(p.x, p.y);
            if (path > 0.05f) continue;
            const float clearance = landmarkClearance(p);
            if (clearance < 6.0f) continue;
            if (glm::length(p - spawn_) < 18.0f) continue;
            const float f = forest(p);
            const float slope = terrain_.slope(p.x, p.y);
            const float roll = rng.next01();
            const float treeChance = 0.012f + 0.55f * f;
            if (roll < treeChance && slope < 0.35f) {
                PropType t;
                const float pick = noise::value(p.x / 90.0f, p.y / 90.0f, seed + 404);
                if (h > 38.0f || (pick < 0.3f && h > 18.0f)) t = PropType::Pine;
                else if (f < 0.1f && rng.chance(0.04f)) t = PropType::Banyan;
                else if (pick > 0.62f) t = PropType::Birch;
                else t = PropType::Oak;
                const float scale = t == PropType::Banyan ? rng.range(0.7f, 0.95f) : rng.range(0.75f, 1.25f);
                addProp(t, p, rng.range(0, kTau), scale);
                continue;
            }
            const float r2 = rng.next01();
            if (r2 < 0.03f + 0.12f * f * (1.0f - f) * 4.0f) {
                addProp(PropType::Bush, p, rng.range(0, kTau), rng.range(0.7f, 1.3f), false);
            } else if (r2 < 0.05f + 0.6f * std::max(0.0f, slope - 0.12f) + 0.03f * smoothstep(40.0f, 70.0f, h)) {
                const float k = rng.next01();
                addProp(k < 0.3f ? PropType::Boulder : (k < 0.7f ? PropType::Rock : PropType::FlatRock), p,
                        rng.range(0, kTau), rng.range(0.5f, 1.4f));
            } else if (f > 0.4f && r2 < 0.08f) {
                addProp(PropType::Log, p, rng.range(0, kTau), rng.range(0.7f, 1.1f));
            }
        }
    }
}

void World::buildColliderGrid() {
    colliderGridRes_ = std::max(1, static_cast<int>(config_.size / colliderCell_));
    colliderGrid_.assign(static_cast<std::size_t>(colliderGridRes_) * static_cast<std::size_t>(colliderGridRes_), {});
    const float half = config_.size * 0.5f;
    for (std::uint32_t i = 0; i < colliders_.size(); ++i) {
        const Collider& c = colliders_[i];
        const int x0 = std::clamp(static_cast<int>((c.center.x - c.radius + half) / colliderCell_), 0, colliderGridRes_ - 1);
        const int x1 = std::clamp(static_cast<int>((c.center.x + c.radius + half) / colliderCell_), 0, colliderGridRes_ - 1);
        const int z0 = std::clamp(static_cast<int>((c.center.y - c.radius + half) / colliderCell_), 0, colliderGridRes_ - 1);
        const int z1 = std::clamp(static_cast<int>((c.center.y + c.radius + half) / colliderCell_), 0, colliderGridRes_ - 1);
        for (int z = z0; z <= z1; ++z) {
            for (int x = x0; x <= x1; ++x) colliderGrid_[static_cast<std::size_t>(z * colliderGridRes_ + x)].push_back(i);
        }
    }
}

bool World::resolveCollision(glm::vec2& pos, float radius) const {
    if (colliderGrid_.empty()) return false;
    const float half = config_.size * 0.5f;
    const int cx = std::clamp(static_cast<int>((pos.x + half) / colliderCell_), 0, colliderGridRes_ - 1);
    const int cz = std::clamp(static_cast<int>((pos.y + half) / colliderCell_), 0, colliderGridRes_ - 1);
    bool hit = false;
    for (int z = std::max(0, cz - 1); z <= std::min(colliderGridRes_ - 1, cz + 1); ++z) {
        for (int x = std::max(0, cx - 1); x <= std::min(colliderGridRes_ - 1, cx + 1); ++x) {
            for (std::uint32_t idx : colliderGrid_[static_cast<std::size_t>(z * colliderGridRes_ + x)]) {
                const Collider& c = colliders_[idx];
                const glm::vec2 d = pos - c.center;
                const float minDist = c.radius + radius;
                const float d2 = glm::dot(d, d);
                if (d2 < minDist * minDist) {
                    const float len = std::sqrt(d2);
                    pos = c.center + (len > 1e-4f ? d / len : glm::vec2(1.0f, 0.0f)) * minDist;
                    hit = true;
                }
            }
        }
    }
    return hit;
}

bool World::blocked(glm::vec2 pos, float radius) const {
    glm::vec2 p = pos;
    return resolveCollision(p, radius);
}

float World::eat(glm::vec2 p, float radius, float strength) {
    const float cellSize = config_.size / static_cast<float>(config_.grassResolution);
    const glm::ivec2 c0 = grass_.cell(p.x - radius, p.y - radius);
    const glm::ivec2 c1 = grass_.cell(p.x + radius, p.y + radius);
    float eaten = 0.0f;
    const int res = config_.grassResolution;
    for (int z = c0.y; z <= c1.y; ++z) {
        for (int x = c0.x; x <= c1.x; ++x) {
            const float d = glm::length(grass_.cellCenter(x, z) - p);
            if (d > radius + cellSize * 0.5f) continue;
            std::uint8_t& v = grass_.at(x, z);
            if (v == 0) continue;
            const float w = std::clamp(1.0f - d / (radius + cellSize * 0.5f), 0.15f, 1.0f);
            const auto take = static_cast<std::uint8_t>(std::min<float>(v, std::ceil(255.0f * strength * w)));
            if (take == 0) continue;
            const bool wasFull = v == grassFull_[static_cast<std::size_t>(z * res + x)];
            v = static_cast<std::uint8_t>(v - take);
            eaten += take;
            if (wasFull) eatenCells_.push_back(static_cast<std::uint32_t>(z * res + x));
            dirty_ = dirty_.z < dirty_.x ? glm::ivec4(x, z, x, z)
                                         : glm::ivec4(std::min(dirty_.x, x), std::min(dirty_.y, z), std::max(dirty_.z, x), std::max(dirty_.w, z));
        }
    }
    const float fullDisc = kPi * 0.6f * 0.6f / (cellSize * cellSize) * 255.0f;
    return eaten / fullDisc;
}

int World::regrow(float dt) {
    regrowAccumulator_ += dt;
    constexpr float kStep = 1.0f;       // seconds between regrowth ticks
    constexpr float kFullRegrow = 150.0f;  // seconds for bare ground to grow back fully
    if (regrowAccumulator_ < kStep) return 0;
    regrowAccumulator_ -= kStep;
    const int res = config_.grassResolution;
    const auto grow = static_cast<int>(std::ceil(255.0f * kStep / kFullRegrow));
    int changed = 0;
    std::size_t keep = 0;
    for (std::size_t i = 0; i < eatenCells_.size(); ++i) {
        const std::uint32_t idx = eatenCells_[i];
        std::uint8_t& v = grass_.data()[idx];
        const std::uint8_t full = grassFull_[idx];
        if (v < full) {
            v = static_cast<std::uint8_t>(std::min<int>(full, v + grow));
            ++changed;
            const int x = static_cast<int>(idx % static_cast<std::uint32_t>(res)), z = static_cast<int>(idx / static_cast<std::uint32_t>(res));
            dirty_ = dirty_.z < dirty_.x ? glm::ivec4(x, z, x, z)
                                         : glm::ivec4(std::min(dirty_.x, x), std::min(dirty_.y, z), std::max(dirty_.z, x), std::max(dirty_.w, z));
        }
        if (v < full) eatenCells_[keep++] = idx;
    }
    eatenCells_.resize(keep);
    return changed;
}

bool World::takeDirtyRect(glm::ivec4& rect) {
    if (dirty_.z < dirty_.x) return false;
    rect = dirty_;
    dirty_ = {0, 0, -1, -1};
    return true;
}

const char* World::propModelName(PropType t) {
    static constexpr const char* kNames[] = {
        "tree_oak", "tree_pine", "tree_birch", "tree_banyan", "tree_apple", "bush", "boulder", "rock", "rock_flat",
        "reeds", "lilypad", "log", "windmill", "cottage", "hut", "well", "cart", "fence", "standing_stone",
        "ruin_pillar", "ruin_arch", "temple", "watchtower", "tent", "campfire", "prayer_flags", "dock", "haystack",
        "sunflower", "signpost", "shrine"};
    static_assert(std::size(kNames) == static_cast<std::size_t>(PropType::Count));
    return kNames[static_cast<std::size_t>(t)];
}

float World::propRadius(PropType t) {
    switch (t) {
        case PropType::Oak: return 0.55f;
        case PropType::Pine: return 0.45f;
        case PropType::Birch: return 0.3f;
        case PropType::Banyan: return 2.6f;
        case PropType::AppleTree: return 0.35f;
        case PropType::Boulder: return 1.5f;
        case PropType::Rock: return 0.8f;
        case PropType::FlatRock: return 1.1f;
        case PropType::Log: return 0.5f;
        case PropType::Windmill: return 4.2f;
        case PropType::Cottage: return 4.0f;
        case PropType::Hut: return 3.0f;
        case PropType::Well: return 1.4f;
        case PropType::Cart: return 1.4f;
        case PropType::Fence: return 0.25f;
        case PropType::StandingStone: return 0.8f;
        case PropType::RuinPillar: return 0.7f;
        case PropType::RuinArch: return 1.0f;
        case PropType::Temple: return 6.5f;
        case PropType::Watchtower: return 2.5f;
        case PropType::Tent: return 2.0f;
        case PropType::Campfire: return 0.8f;
        case PropType::Haystack: return 1.6f;
        case PropType::Signpost: return 0.2f;
        case PropType::Shrine: return 1.2f;
        default: return 0.0f;
    }
}

}  // namespace ashwa
