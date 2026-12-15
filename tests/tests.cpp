// Ashwa unit and integration tests (no GPU needed). A tiny self-contained harness:
//   ashwa_tests            run everything
//   ashwa_tests world      run tests whose name contains "world"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <set>
#include <string>
#include <vector>

#include <cgltf/cgltf.h>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "anim/BipedAnimator.h"
#include "anim/QuadrupedAnimator.h"
#include "anim/Skeleton.h"
#include "audio/Synth.h"
#include "core/Input.h"
#include "core/MathUtil.h"
#include "game/Atmosphere.h"
#include "game/Breeds.h"
#include "game/Horse.h"
#include "game/Npc.h"
#include "world/World.h"

using namespace ashwa;

namespace {

struct Test {
    std::string name;
    std::function<void()> fn;
};
std::vector<Test>& registry() {
    static std::vector<Test> tests;
    return tests;
}
struct Register {
    Register(const char* name, std::function<void()> fn) { registry().push_back({name, std::move(fn)}); }
};
int g_failures = 0;
std::string g_current;

#define TEST(name)                                         \
    static void test_##name();                             \
    static Register reg_##name(#name, test_##name);        \
    static void test_##name()

#define CHECK(cond)                                                                                     \
    do {                                                                                                \
        if (!(cond)) {                                                                                  \
            std::printf("  FAIL %s:%d [%s] %s\n", __FILE__, __LINE__, g_current.c_str(), #cond);        \
            ++g_failures;                                                                               \
        }                                                                                               \
    } while (0)

#define CHECK_MSG(cond, ...)                                                                            \
    do {                                                                                                \
        if (!(cond)) {                                                                                  \
            std::printf("  FAIL %s:%d [%s] %s: ", __FILE__, __LINE__, g_current.c_str(), #cond);        \
            std::printf(__VA_ARGS__);                                                                   \
            std::printf("\n");                                                                          \
            ++g_failures;                                                                               \
        }                                                                                               \
    } while (0)

World& sharedWorld() {
    static World world;
    return world;
}

const Landmark& landmark(const World& w, const std::string& name) {
    for (const Landmark& l : w.landmarks()) {
        if (l.name == name) return l;
    }
    return w.landmarks().front();
}

/// Drives a horse with a constant intent for `seconds` at 60 Hz.
HorseEvents drive(Horse& h, World& w, const HorseIntent& in, float seconds) {
    HorseEvents total;
    for (int i = 0; i < static_cast<int>(seconds * 60.0f); ++i) {
        HorseEvents ev;
        HorseIntent step = in;
        if (i > 0) step.jump = step.neigh = step.rear = false;  // presses are one frame
        h.update(1.0f / 60.0f, step, w, ev);
        total.hoofbeats += ev.hoofbeats;
        total.jumped |= ev.jumped;
        total.landed |= ev.landed;
        total.bite |= ev.bite;
        total.eaten += ev.eaten;
        total.neighed |= ev.neighed;
        total.reared |= ev.reared;
    }
    return total;
}

/// A quadruped skeleton with the shared bone names, laid out like a horse.
Skeleton testQuadruped() {
    std::vector<Joint> j;
    const auto add = [&](const char* name, int parent, glm::vec3 t) {
        Joint x;
        x.name = name;
        x.parent = parent;
        x.restTranslation = t;
        j.push_back(x);
        return static_cast<int>(j.size() - 1);
    };
    const int root = add("root", -1, {0, 1.38f, 0});
    const int sr = add("spine_r", root, {0, 0, 0});
    const int sf = add("spine_f", root, {0, 0, 0});
    const int n1 = add("neck1", sf, {0, -0.1f, 0.64f});
    const int n2 = add("neck2", n1, {0, 0.27f, 0.27f});
    const int head = add("head", n2, {0, 0.25f, 0.2f});
    add("ear_L", head, {0.06f, 0.03f, 0});
    add("ear_R", head, {-0.06f, 0.03f, 0});
    int t = add("tail1", sr, {0, 0.08f, -0.76f});
    for (int i = 2; i <= 4; ++i) t = add(("tail" + std::to_string(i)).c_str(), t, {0, -0.08f, -0.06f});
    for (const char* s : {"L", "R"}) {
        const float x = s[0] == 'L' ? 0.18f : -0.18f;
        const std::string S = s;
        int a = add(("scap_" + S).c_str(), sf, {x * 0.7f, 0.06f, 0.36f});
        a = add(("uarm_" + S).c_str(), a, {x * 0.3f, -0.32f, 0.3f});
        a = add(("farm_" + S).c_str(), a, {0, -0.25f, -0.2f});
        a = add(("fcan_" + S).c_str(), a, {0, -0.5f, 0.02f});
        add(("fpas_" + S).c_str(), a, {0, -0.3f, 0.01f});
        int b = add(("thigh_" + S).c_str(), sr, {x, -0.12f, -0.42f});
        b = add(("shin_" + S).c_str(), b, {0, -0.32f, 0.12f});
        b = add(("hcan_" + S).c_str(), b, {0, -0.38f, -0.36f});
        add(("hpas_" + S).c_str(), b, {0, -0.4f, 0.05f});
    }
    return Skeleton(j, glm::mat4(1.0f));
}

bool finite(const glm::quat& q) { return std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z) && std::isfinite(q.w); }

std::filesystem::path modelDir() { return std::filesystem::path(AW_SOURCE_ASSET_DIR) / "models"; }

/// Joint names of the first skin in a .glb, or empty if it has none / fails to parse.
std::set<std::string> skinJoints(const std::filesystem::path& file, bool& parsed, std::size_t& vertices) {
    std::set<std::string> names;
    parsed = false;
    vertices = 0;
    cgltf_options options{};
    cgltf_data* data = nullptr;
    if (cgltf_parse_file(&options, file.string().c_str(), &data) != cgltf_result_success) return names;
    if (cgltf_load_buffers(&options, data, file.string().c_str()) != cgltf_result_success || cgltf_validate(data) != cgltf_result_success) {
        cgltf_free(data);
        return names;
    }
    parsed = true;
    for (cgltf_size m = 0; m < data->meshes_count; ++m) {
        for (cgltf_size p = 0; p < data->meshes[m].primitives_count; ++p) {
            const cgltf_primitive& prim = data->meshes[m].primitives[p];
            bool color = false, uv = false;
            for (cgltf_size a = 0; a < prim.attributes_count; ++a) {
                if (prim.attributes[a].type == cgltf_attribute_type_position) vertices += prim.attributes[a].data->count;
                color |= prim.attributes[a].type == cgltf_attribute_type_color;
                uv |= prim.attributes[a].type == cgltf_attribute_type_texcoord;
            }
            if (!color || !uv) parsed = false;  // the engine needs vertex colour and the material id in UV
        }
    }
    if (data->skins_count > 0) {
        for (cgltf_size i = 0; i < data->skins[0].joints_count; ++i) {
            if (data->skins[0].joints[i]->name) names.insert(data->skins[0].joints[i]->name);
        }
    }
    cgltf_free(data);
    return names;
}

}  // namespace

// ------------------------------------------------------------------------------- world

TEST(world_is_deterministic) {
    WorldConfig small;
    small.heightResolution = 257;
    small.biomeResolution = 256;
    small.grassResolution = 512;
    World a(small), b(small);
    CHECK(a.props().size() == b.props().size());
    CHECK(!a.props().empty());
    for (float x = -900.0f; x <= 900.0f; x += 150.0f) {
        for (float z = -900.0f; z <= 900.0f; z += 150.0f) CHECK(a.height({x, z}) == b.height({x, z}));
    }
    WorldConfig other = small;
    other.seed = 1234;
    World c(other);
    bool differs = false;
    for (float x = -600.0f; x <= 600.0f; x += 100.0f) differs |= std::abs(c.height({x, 0.0f}) - a.height({x, 0.0f})) > 0.01f;
    CHECK(differs);
}

TEST(world_spawn_is_a_grassy_meadow) {
    World& w = sharedWorld();
    const glm::vec2 s = w.spawnPoint();
    CHECK(w.waterDepth(s) == 0.0f);
    CHECK(!w.blocked(s, 1.0f));
    CHECK_MSG(w.grass(s) > 0.5f, "grass %.2f", w.grass(s));
    CHECK(w.terrain().slope(s.x, s.y) < 0.3f);
}

TEST(world_has_all_landmarks_reachable) {
    World& w = sharedWorld();
    CHECK(w.landmarks().size() == 12);
    for (const Landmark& l : w.landmarks()) {
        CHECK_MSG(std::abs(l.center.x) < w.playRadius() && std::abs(l.center.y) < w.playRadius(), "%s", l.name.c_str());
        CHECK(!l.name.empty() && !l.blurb.empty());
    }
    // every trail is mostly on dry land
    for (const Path& p : w.trails()) {
        int wet = 0;
        for (glm::vec2 q : p.points) wet += w.waterDepth(q) > 0.3f ? 1 : 0;
        CHECK(wet * 10 < static_cast<int>(p.points.size()));
    }
}

TEST(world_lakes_hold_water) {
    World& w = sharedWorld();
    CHECK(w.lakes().size() >= 2);
    for (const Lake& l : w.lakes()) {
        CHECK_MSG(w.waterDepth(l.center) > 1.0f, "depth %.2f", w.waterDepth(l.center));
        CHECK(w.waterDepth(l.center + glm::vec2(l.radius * 1.6f, 0.0f)) < 0.05f);
    }
}

TEST(world_is_ringed_by_mountains) {
    World& w = sharedWorld();
    const float e = w.terrain().size() * 0.5f - 10.0f;
    for (float t = -e; t <= e; t += 128.0f) {
        CHECK(w.height({t, e}) > 60.0f);
        CHECK(w.height({e, t}) > 60.0f);
        CHECK(w.height({-e, t}) > 60.0f);
        CHECK(w.height({t, -e}) > 60.0f);
    }
}

TEST(world_props_cover_every_type) {
    World& w = sharedWorld();
    std::set<PropType> seen;
    for (const Prop& p : w.props()) {
        seen.insert(p.type);
        CHECK(std::isfinite(p.position.y));
    }
    CHECK_MSG(seen.size() == static_cast<std::size_t>(PropType::Count), "%zu types", seen.size());
    for (const Prop& p : w.props()) {
        if (p.type == PropType::LilyPad) CHECK(std::abs(p.position.y - w.waterLevel()) < 0.1f);
    }
}

TEST(world_collision_pushes_out) {
    World& w = sharedWorld();
    for (const Prop& p : w.props()) {
        if (p.type != PropType::Boulder) continue;
        glm::vec2 q{p.position.x + 0.1f, p.position.z};
        CHECK(w.blocked(q, 0.5f));
        CHECK(w.resolveCollision(q, 0.5f));
        CHECK(!w.blocked(q, 0.45f));
        break;
    }
}

TEST(world_grass_is_eaten_and_regrows) {
    WorldConfig cfg;
    cfg.props = false;
    World w(cfg);
    const glm::vec2 p = w.spawnPoint() + glm::vec2(3.0f, 2.0f);
    const float before = w.grass(p);
    CHECK(before > 0.5f);
    float eaten = 0.0f;
    for (int i = 0; i < 12; ++i) eaten += w.eat(p, 0.6f, 0.4f);
    CHECK(eaten > 0.5f);
    CHECK_MSG(w.grass(p) < before * 0.3f, "after %.2f before %.2f", w.grass(p), before);
    glm::ivec4 rect;
    CHECK(w.takeDirtyRect(rect));
    CHECK(rect.z >= rect.x && rect.w >= rect.y);
    CHECK(!w.takeDirtyRect(rect));
    // eating bare ground gives nothing
    CHECK(w.eat(p, 0.6f, 0.4f) < 0.05f);
    for (int s = 0; s < 75; ++s) w.regrow(1.0f);
    const float half = w.grass(p);
    CHECK(half > w.grass(p) * 0.0f && half < before);
    for (int s = 0; s < 120; ++s) w.regrow(1.0f);
    CHECK_MSG(w.grass(p) > before * 0.9f, "regrown %.2f of %.2f", w.grass(p), before);
}

// ------------------------------------------------------------------------------- horse

TEST(horse_reaches_each_gait) {
    World& w = sharedWorld();
    Horse h(kBreeds[0], w.spawnPoint(), 0.0f);
    h.teleport(w.spawnPoint(), 2.4f, w);
    HorseIntent in;
    in.move = forwardOf(2.4f) * 0.3f;
    in.walk = true;
    drive(h, w, in, 3.0f);
    CHECK_MSG(h.gait() == Gait::Walk, "%s %.2f", gaitName(h.gait()), h.speed());
    in.walk = false;
    in.move = forwardOf(2.4f);
    drive(h, w, in, 3.0f);
    CHECK_MSG(h.gait() == Gait::Canter || h.gait() == Gait::Trot, "%s", gaitName(h.gait()));
    in.sprint = true;
    const HorseEvents ev = drive(h, w, in, 4.0f);
    CHECK_MSG(h.gait() == Gait::Gallop, "%s %.2f", gaitName(h.gait()), h.speed());
    CHECK(h.speed() > 10.0f);
    CHECK(ev.hoofbeats > 10);
    in = {};
    drive(h, w, in, 5.0f);
    CHECK(h.speed() < 0.2f);
    CHECK(h.gait() == Gait::Stand);
}

TEST(horse_stamina_drains_and_recovers) {
    World& w = sharedWorld();
    Horse h(kBreeds[2], w.spawnPoint(), 2.4f);
    h.teleport(w.spawnPoint(), 2.4f, w);
    HorseIntent in;
    in.move = forwardOf(2.4f);
    in.sprint = true;
    drive(h, w, in, 8.0f);
    const float tired = h.stamina();
    CHECK_MSG(tired < 0.9f, "%.2f", tired);
    drive(h, w, HorseIntent{}, 15.0f);
    CHECK(h.stamina() > tired + 0.2f);
}

TEST(horse_grazing_fills_the_belly) {
    WorldConfig cfg;
    cfg.props = false;
    World w(cfg);
    Horse h(kBreeds[0], w.spawnPoint(), 0.0f);
    h.teleport(w.spawnPoint(), 0.0f, w);
    h.setFullness(0.2f);
    const glm::vec2 m = h.muzzle();
    const float grassBefore = w.grass(m);
    HorseIntent in;
    in.eat = true;
    const HorseEvents ev = drive(h, w, in, 12.0f);
    CHECK(ev.bite);
    CHECK(ev.eaten > 0.0f);
    CHECK_MSG(h.fullness() > 0.22f, "%.3f", h.fullness());
    CHECK(h.grazing());
    CHECK(w.grass(m) < grassBefore);
    CHECK(h.totalEaten() > 0.0f);
}

TEST(horse_will_not_swim_into_deep_water) {
    World& w = sharedWorld();
    const Lake& lake = w.lakes().front();
    const glm::vec2 start = lake.center + glm::vec2(lake.radius * 1.5f, 0.0f);
    Horse h(kBreeds[0], start, 0.0f);
    h.teleport(start, headingOf(lake.center - start), w);
    HorseIntent in;
    in.move = glm::normalize(lake.center - start);
    for (int i = 0; i < 60 * 30; ++i) {
        HorseEvents ev;
        h.update(1.0f / 60.0f, in, w, ev);
        CHECK(h.waterDepth() < 1.3f);
    }
    CHECK(glm::length(h.position() - lake.center) > lake.radius * 0.5f);
}

TEST(horse_jumps_and_lands) {
    World& w = sharedWorld();
    Horse h(kBreeds[0], w.spawnPoint(), 0.0f);
    h.teleport(w.spawnPoint(), 2.4f, w);
    HorseIntent in;
    in.move = forwardOf(2.4f);
    drive(h, w, in, 2.0f);
    in.jump = true;
    bool airborne = false;
    bool landed = false;
    for (int i = 0; i < 180; ++i) {
        HorseEvents ev;
        h.update(1.0f / 60.0f, in, w, ev);
        in.jump = false;
        airborne |= h.airborne();
        landed |= ev.landed;
    }
    CHECK(airborne);
    CHECK(landed);
    CHECK(!h.airborne());
    CHECK(std::abs(h.position3().y - w.height(h.position())) < 0.3f);
}

TEST(horse_stays_in_the_valley) {
    World& w = sharedWorld();
    const glm::vec2 start{w.playRadius() - 30.0f, 0.0f};
    Horse h(kBreeds[3], start, 0.0f);
    h.teleport(start, kPi * 0.5f, w);
    HorseIntent in;
    in.move = {1.0f, 0.0f};
    in.sprint = true;
    drive(h, w, in, 20.0f);
    CHECK_MSG(h.position().x < w.playRadius() + 1.0f, "x %.1f limit %.1f", h.position().x, w.playRadius());
}

TEST(horse_breeds_differ) {
    const Horse fast(kBreeds[2], {}, 0.0f);   // thoroughbred
    const Horse heavy(kBreeds[5], {}, 0.0f);  // clydesdale
    CHECK(fast.topSpeed() > heavy.topSpeed());
    std::set<std::string> ids;
    for (const BreedInfo& b : kBreeds) {
        ids.insert(b.id);
        CHECK(b.speed > 0.5f && b.speed < 1.5f);
        CHECK(b.scale > 0.5f && b.scale < 1.3f);
    }
    CHECK(ids.size() == kBreedCount);
}

TEST(horse_rear_and_neigh) {
    World& w = sharedWorld();
    Horse h(kBreeds[0], w.spawnPoint(), 0.0f);
    h.teleport(w.spawnPoint(), 0.0f, w);
    HorseIntent in;
    in.rear = true;
    const HorseEvents ev = drive(h, w, in, 0.5f);
    CHECK(ev.reared);
    CHECK(h.rearAmount() > 0.2f);
    drive(h, w, HorseIntent{}, 4.0f);
    CHECK(h.rearAmount() < 0.05f);
    in = {};
    in.neigh = true;
    CHECK(drive(h, w, in, 0.2f).neighed);
}

// ---------------------------------------------------------------------------- animation

TEST(animator_poses_are_sane_for_every_gait) {
    const Skeleton sk = testQuadruped();
    QuadrupedAnimator anim(sk);
    Pose pose;
    std::vector<glm::mat4> skin, scratch;
    for (float gait = 0.0f; gait <= 4.0f; gait += 0.5f) {
        for (float phase = 0.0f; phase < 1.0f; phase += 0.125f) {
            LocomotionState s;
            s.gait = gait;
            s.phase = phase;
            s.speed = gait * 3.0f;
            s.time = phase * 3.0f;
            anim.evaluate(s, pose);
            CHECK(pose.rotation.size() == sk.size());
            for (const glm::quat& q : pose.rotation) {
                CHECK(finite(q));
                CHECK(std::abs(glm::length(q) - 1.0f) < 1e-3f);
            }
            sk.skinMatrices(pose, glm::mat4(1.0f), skin, scratch);
            for (const glm::mat4& m : skin) CHECK(std::isfinite(m[3][0]) && std::isfinite(m[3][1]));
        }
    }
}

TEST(animator_moves_legs_out_of_phase) {
    const Skeleton sk = testQuadruped();
    QuadrupedAnimator anim(sk);
    Pose pose;
    LocomotionState s;
    s.gait = 2.0f;  // trot: diagonal pairs move together, laterals oppose
    s.phase = 0.2f;
    s.speed = 3.9f;
    anim.evaluate(s, pose);
    const auto rot = [&](const char* name) { return pose.rotation[static_cast<std::size_t>(sk.find(name))]; };
    // the two front legs are half a stride apart, so their swing rotations differ
    const float sameness = std::abs(glm::dot(rot("farm_L"), rot("farm_R")));
    CHECK_MSG(sameness < 0.999f, "front legs move together (dot %.5f)", sameness);
    const float hindSameness = std::abs(glm::dot(rot("shin_L"), rot("shin_R")));
    CHECK_MSG(hindSameness < 0.999f, "hind legs move together (dot %.5f)", hindSameness);
    // standing still is close to the rest pose
    LocomotionState stand;
    anim.evaluate(stand, pose);
    float maxAngle = 0.0f;
    for (const glm::quat& q : pose.rotation) maxAngle = std::max(maxAngle, glm::angle(q));
    CHECK_MSG(maxAngle < 0.5f, "%.3f", maxAngle);
}

TEST(animator_rears_up) {
    const Skeleton sk = testQuadruped();
    QuadrupedAnimator anim(sk);
    Pose pose;
    LocomotionState s;
    s.rear = 1.0f;
    anim.evaluate(s, pose);
    std::vector<glm::mat4> g;
    sk.globals(pose, g);
    const float headY = g[static_cast<std::size_t>(sk.find("head"))][3][1];
    LocomotionState stand;
    anim.evaluate(stand, pose);
    sk.globals(pose, g);
    CHECK(headY > g[static_cast<std::size_t>(sk.find("head"))][3][1] + 0.3f);
}

// ---------------------------------------------------------------------------------- npcs

TEST(npcs_populate_the_valley) {
    World& w = sharedWorld();
    NpcSystem npcs(5);
    npcs.populate(w);
    CHECK(npcs.countActive(Species::Sheep) >= 10);
    CHECK(npcs.countActive(Species::Cow) >= 3);
    CHECK(npcs.countActive(Species::WildHorse) >= 5);
    CHECK(npcs.countActive(Species::Person) >= 4);
    CHECK(npcs.countActive(Species::Dog) >= 1);
    for (const Npc& n : npcs.npcs()) CHECK_MSG(w.waterDepth(n.position) < 0.3f, "%s in water", traits(n.species).name);
}

TEST(npcs_spawn_wildlife_and_deer_flee) {
    World& w = sharedWorld();
    NpcSystem npcs(9);
    Horse h(kBreeds[0], w.spawnPoint(), 0.0f);
    h.teleport(w.spawnPoint(), 0.0f, w);
    NpcEvents ev;
    for (int i = 0; i < 200; ++i) npcs.update(0.05f, h, false, w, ev, 12.0f);
    CHECK(npcs.countActive(Species::Bird) > 0);
    CHECK(npcs.countActive(Species::Rabbit) + npcs.countActive(Species::Deer) > 0);
    // put a deer right next to a galloping horse
    Npc* deer = nullptr;
    for (Npc& n : npcs.npcs()) {
        if (n.species == Species::Deer) deer = &n;
    }
    if (!deer) return;
    HorseIntent gallop;
    gallop.move = forwardOf(0.0f);
    gallop.sprint = true;
    drive(h, w, gallop, 4.0f);
    deer->position = h.position() + forwardOf(h.heading()) * 8.0f;
    deer->state = NpcState::Graze;
    const float d0 = glm::length(deer->position - h.position());
    NpcEvents fled;
    npcs.update(0.05f, h, false, w, fled, 12.0f);
    CHECK(!fled.fled.empty());
    for (int i = 0; i < 40; ++i) npcs.update(0.05f, h, false, w, fled, 12.0f);
    CHECK(glm::length(deer->position - h.position()) > d0);
}

TEST(npcs_villagers_offer_treats) {
    World& w = sharedWorld();
    NpcSystem npcs(3);
    npcs.populate(w);
    const Npc* villager = nullptr;
    for (const Npc& n : npcs.npcs()) {
        if (n.species == Species::Person && n.trail < 0) villager = &n;
    }
    CHECK(villager != nullptr);
    if (!villager) return;
    const glm::vec2 at = villager->position + glm::vec2(0.0f, 3.0f);
    Horse h(kBreeds[0], at, 0.0f);
    h.teleport(at, headingOf(villager->position - at), w);
    NpcEvents ev;
    bool offered = false, eaten = false;
    for (int i = 0; i < 400 && !eaten; ++i) {
        NpcEvents step;
        const bool eat = offered;
        npcs.update(0.05f, h, eat, w, step, 12.0f);
        offered |= npcs.offeringNear(h.muzzle(), kTreatReach) >= 0;
        eaten |= step.treatEaten;
    }
    CHECK(offered);
    CHECK(eaten);
}

// ---------------------------------------------------------------------------- atmosphere

TEST(atmosphere_follows_the_day) {
    const Environment noon = computeEnvironment(12.0f, 0.0f, 0.2f, {1, 0});
    const Environment dawn = computeEnvironment(6.6f, 0.0f, 0.2f, {1, 0});
    const Environment night = computeEnvironment(0.0f, 0.0f, 0.2f, {1, 0});
    CHECK(noon.trueSunDirection.y > 0.7f);
    CHECK(night.trueSunDirection.y < -0.5f);
    CHECK(noon.night < 0.01f);
    CHECK(night.night > 0.99f);
    const auto lum = [](glm::vec3 c) { return c.r * 0.2126f + c.g * 0.7152f + c.b * 0.0722f; };
    CHECK(lum(noon.sunColor) > lum(dawn.sunColor));
    CHECK(lum(noon.skyAmbient) > lum(night.skyAmbient));
    // low sun is warm (red beats blue)
    CHECK(dawn.sunColor.r > dawn.sunColor.b);
    // daylight sky is blue
    CHECK(noon.skyAmbient.b > noon.skyAmbient.r);
    for (float h = 0.0f; h < 24.0f; h += 0.5f) {
        const Environment e = computeEnvironment(h, 0.0f, 0.5f, {1, 0});
        for (int i = 0; i < 3; ++i) {
            CHECK(std::isfinite(e.sunColor[i]) && e.sunColor[i] >= 0.0f);
            CHECK(std::isfinite(e.fogColor[i]) && e.fogColor[i] >= 0.0f);
        }
        CHECK(e.sunDirection.y > 0.0f);  // the key light (sun or moon) is never below the ground
    }
}

// --------------------------------------------------------------------------------- audio

TEST(audio_sounds_are_well_formed) {
    for (std::size_t i = 0; i < static_cast<std::size_t>(Sfx::Count); ++i) {
        const std::vector<float> s = synth::generate(static_cast<Sfx>(i));
        CHECK_MSG(s.size() > 1000, "sfx %zu has %zu samples", i, s.size());
        float peak = 0.0f;
        for (float v : s) {
            CHECK(std::isfinite(v));
            peak = std::max(peak, std::abs(v));
        }
        CHECK_MSG(peak > 0.1f && peak <= 1.0f, "sfx %zu peak %.3f", i, peak);
    }
    for (std::size_t i = 0; i < static_cast<std::size_t>(Loop::Count); ++i) {
        const std::vector<float> s = synth::generate(static_cast<Loop>(i));
        CHECK(s.size() > static_cast<std::size_t>(synth::kSampleRate));
        // loops must not click at the seam
        CHECK_MSG(std::abs(s.front() - s.back()) < 0.2f, "loop %zu seam %.3f", i, std::abs(s.front() - s.back()));
    }
    CHECK(!synth::generateMusic(MusicStyle::Night).empty());
}

// -------------------------------------------------------------------------------- assets

TEST(assets_horses_are_rigged) {
    const std::set<std::string> required = {"root", "spine_f", "spine_r", "neck1", "neck2", "head", "ear_L", "ear_R",
                                            "tail1", "tail4", "uarm_L", "farm_R", "fcan_L", "fpas_R", "thigh_L",
                                            "shin_R", "hcan_L", "hpas_R"};
    for (const BreedInfo& b : kBreeds) {
        bool ok = false;
        std::size_t verts = 0;
        const auto joints = skinJoints(modelDir() / (std::string("horse_") + b.id + ".glb"), ok, verts);
        CHECK_MSG(ok, "horse_%s.glb", b.id);
        CHECK_MSG(verts > 20000, "horse_%s has %zu vertices", b.id, verts);
        for (const std::string& r : required) CHECK_MSG(joints.count(r), "horse_%s lacks %s", b.id, r.c_str());
    }
}

TEST(assets_animals_and_people_are_rigged) {
    for (const char* name : {"deer", "cow", "sheep", "fox", "dog", "rabbit"}) {
        bool ok = false;
        std::size_t verts = 0;
        const auto j = skinJoints(modelDir() / (std::string(name) + ".glb"), ok, verts);
        CHECK_MSG(ok, "%s", name);
        CHECK_MSG(j.count("uarm_L") && j.count("hpas_R") && j.count("head") && j.count("tail1"), "%s rig", name);
    }
    bool ok = false;
    std::size_t verts = 0;
    auto j = skinJoints(modelDir() / "bird.glb", ok, verts);
    CHECK(ok && j.count("wing_L") && j.count("wing_R") && j.count("head"));
    for (const char* name : {"person_farmer", "person_woman", "person_child", "person_hiker"}) {
        j = skinJoints(modelDir() / (std::string(name) + ".glb"), ok, verts);
        CHECK_MSG(ok, "%s", name);
        for (const char* bone : {"hips", "chest", "head", "upperarm_L", "forearm_R", "thigh_L", "shin_R", "foot_L"}) {
            CHECK_MSG(j.count(bone), "%s lacks %s", name, bone);
        }
    }
}

TEST(assets_every_prop_exists) {
    for (int t = 0; t < static_cast<int>(PropType::Count); ++t) {
        const std::string name = World::propModelName(static_cast<PropType>(t));
        bool ok = false;
        std::size_t verts = 0;
        skinJoints(modelDir() / (name + ".glb"), ok, verts);
        CHECK_MSG(ok && verts > 0, "%s", name.c_str());
    }
    // trees have three levels of detail, each lighter than the last
    for (const char* tree : {"tree_oak", "tree_pine", "tree_birch", "tree_banyan", "tree_apple"}) {
        std::size_t v[3] = {0, 0, 0};
        for (int l = 0; l < 3; ++l) {
            bool ok = false;
            const std::string file = l == 0 ? std::string(tree) : std::string(tree) + "_lod" + std::to_string(l);
            skinJoints(modelDir() / (file + ".glb"), ok, v[l]);
            CHECK_MSG(ok, "%s", file.c_str());
        }
        CHECK_MSG(v[0] > v[1] && v[1] >= v[2], "%s lods %zu %zu %zu", tree, v[0], v[1], v[2]);
    }
}

// ---------------------------------------------------------------------------------- input

TEST(touch_buttons_fit_on_screen) {
    for (float aspect : {1.33f, 1.78f, 2.0f, 2.22f, 2.4f}) {
        const auto buttons = TouchLayout::buttons(aspect);
        for (std::size_t i = 0; i < buttons.size(); ++i) {
            const TouchButton& b = buttons[i];
            const float rx = b.radius / aspect;
            CHECK_MSG(b.center.x - rx >= 0.0f && b.center.x + rx <= 1.0f, "%s x at aspect %.2f", b.label, aspect);
            CHECK(b.center.y - b.radius >= 0.0f && b.center.y + b.radius <= 1.0f);
            CHECK(b.center.x > TouchLayout::kStickZone || b.action == Action::Pause);
            for (std::size_t k = i + 1; k < buttons.size(); ++k) {
                const glm::vec2 d = (b.center - buttons[k].center) * glm::vec2(aspect, 1.0f);
                CHECK_MSG(glm::length(d) > b.radius + buttons[k].radius, "%s overlaps %s", b.label, buttons[k].label);
            }
        }
    }
}

int main(int argc, char** argv) {
    const std::string filter = argc > 1 ? argv[1] : "";
    int run = 0;
    for (const Test& t : registry()) {
        if (!filter.empty() && t.name.find(filter) == std::string::npos) continue;
        g_current = t.name;
        const int before = g_failures;
        t.fn();
        ++run;
        std::printf("%s %s\n", g_failures == before ? "[ ok ]" : "[FAIL]", t.name.c_str());
    }
    std::printf("%d tests, %d failed checks\n", run, g_failures);
    return g_failures == 0 ? 0 : 1;
}
