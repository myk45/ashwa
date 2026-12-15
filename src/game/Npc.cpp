#include "game/Npc.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "core/MathUtil.h"
#include "game/Horse.h"
#include "world/World.h"

namespace ashwa {
namespace {

constexpr SpeciesTraits kTraits[] = {
    {"Deer", 1.2f, 9.5f, 28.0f, 0.45f, 1.3f, 1.0f, true},
    {"Rabbit", 0.8f, 6.5f, 11.0f, 0.15f, 0.5f, 1.0f, true},
    {"Sheep", 0.7f, 3.2f, 9.0f, 0.4f, 0.9f, 1.0f, true},
    {"Cow", 0.8f, 2.5f, 0.0f, 0.7f, 1.4f, 1.0f, true},
    {"Fox", 1.4f, 8.0f, 20.0f, 0.25f, 0.8f, 1.0f, true},
    {"Dog", 1.5f, 6.0f, 0.0f, 0.3f, 0.9f, 1.0f, true},
    {"Horse", 1.6f, 11.5f, 0.0f, 0.6f, 1.7f, 1.0f, true},
    {"Person", 1.25f, 3.2f, 0.0f, 0.3f, 1.4f, 1.0f, false},
    {"Bird", 0.4f, 9.0f, 13.0f, 0.1f, 0.2f, 1.0f, false},
};
static_assert(std::size(kTraits) == static_cast<std::size_t>(Species::Count));

constexpr const char* kWildBreeds[] = {"mustang", "appaloosa", "pinto", "palomino", "marwari", "arabian"};
constexpr const char* kPeople[] = {"person_farmer", "person_woman", "person_child", "person_hiker"};

float gaitFromSpeed(float s, float walk) {
    // map speed onto the quadruped gait coordinate, relative to the species' walking pace
    const float w = std::max(walk, 0.1f);
    if (s < w) return s / w;
    if (s < w * 2.3f) return 1.0f + (s - w) / (w * 1.3f);
    if (s < w * 4.2f) return 2.0f + (s - w * 2.3f) / (w * 1.9f);
    return std::min(4.0f, 3.0f + (s - w * 4.2f) / (w * 3.0f));
}

}  // namespace

const SpeciesTraits& traits(Species s) { return kTraits[static_cast<std::size_t>(s)]; }

NpcSystem::NpcSystem(std::uint64_t seed) : rng_(seed) {}

int NpcSystem::spawn(Species s, glm::vec2 p, const World& world, const std::string& model) {
    Npc n;
    n.species = s;
    n.model = model;
    n.position = p;
    n.y = world.height(p);
    n.heading = rng_.range(-kPi, kPi);
    n.targetHeading = n.heading;
    n.seed = rng_.range(0.0f, 100.0f);
    n.scale = traits(s).scale * rng_.range(0.9f, 1.1f);
    n.timer = rng_.range(1.0f, 6.0f);
    n.state = NpcState::Graze;
    n.anchor = p;
    npcs_.push_back(n);
    return static_cast<int>(npcs_.size() - 1);
}

void NpcSystem::populate(const World& world) {
    npcs_.clear();
    const auto landmark = [&](const char* name) {
        for (const Landmark& l : world.landmarks()) {
            if (l.name == name) return l.center;
        }
        return glm::vec2(0.0f);
    };
    const auto freeSpot = [&](glm::vec2 c, float r) {
        for (int tries = 0; tries < 30; ++tries) {
            const glm::vec2 p = c + rng_.inDisc() * r;
            if (world.waterDepth(p) <= 0.0f && !world.blocked(p, 0.6f) && world.terrain().slope(p.x, p.y) < 0.35f) return p;
        }
        return c;
    };
    // sheep at the shepherd's camp and on windmill hill
    for (const char* site : {"Shepherd's Camp", "Windmill Hill"}) {
        const glm::vec2 c = landmark(site) + glm::vec2(18.0f, -16.0f);
        const int g = nextGroup_++;
        for (int i = 0; i < 9; ++i) {
            const int idx = spawn(Species::Sheep, freeSpot(c, 10.0f), world, "sheep");
            npcs_[static_cast<std::size_t>(idx)].group = g;
            npcs_[static_cast<std::size_t>(idx)].persistent = true;
            npcs_[static_cast<std::size_t>(idx)].anchor = c;
            npcs_[static_cast<std::size_t>(idx)].anchorRadius = 22.0f;
        }
    }
    // cows near the village
    {
        const glm::vec2 c = landmark("Hillside Village") + glm::vec2(-55.0f, 35.0f);
        for (int i = 0; i < 5; ++i) {
            const int idx = spawn(Species::Cow, freeSpot(c, 14.0f), world, "cow");
            npcs_[static_cast<std::size_t>(idx)].persistent = true;
            npcs_[static_cast<std::size_t>(idx)].anchor = c;
            npcs_[static_cast<std::size_t>(idx)].anchorRadius = 30.0f;
        }
    }
    // the wild herd
    {
        const glm::vec2 c = landmark("Wild Horse Valley");
        const int g = nextGroup_++;
        for (int i = 0; i < 7; ++i) {
            const std::string model = std::string("horse_") + kWildBreeds[static_cast<std::size_t>(i) % std::size(kWildBreeds)];
            const int idx = spawn(Species::WildHorse, freeSpot(c, 25.0f), world, model);
            Npc& n = npcs_[static_cast<std::size_t>(idx)];
            n.group = g;
            n.persistent = true;
            n.anchor = c;
            n.anchorRadius = 80.0f;
            n.scale = rng_.range(0.92f, 1.04f);
        }
    }
    // villagers walk the trails; some have dogs
    for (int i = 0; i < 6; ++i) {
        if (world.trails().empty()) break;
        const int trail = rng_.rangeInt(0, static_cast<int>(world.trails().size()) - 1);
        const Path& path = world.trails()[static_cast<std::size_t>(trail)];
        const float t = rng_.range(0.1f, 0.9f);
        const auto at = static_cast<std::size_t>(t * static_cast<float>(path.points.size() - 1));
        const int idx = spawn(Species::Person, path.points[at], world, kPeople[static_cast<std::size_t>(i) % std::size(kPeople)]);
        Npc& n = npcs_[static_cast<std::size_t>(idx)];
        n.persistent = true;
        n.trail = trail;
        n.trailT = static_cast<float>(at);
        n.trailDir = rng_.chance(0.5f) ? 1 : -1;
        n.state = NpcState::Travel;
        n.scale = n.model == "person_child" ? 1.0f : rng_.range(0.95f, 1.05f);
        if (i % 2 == 0) {
            const int d = spawn(Species::Dog, path.points[at] + glm::vec2(1.5f, 0.5f), world, "dog");
            npcs_[static_cast<std::size_t>(d)].owner = idx;
            npcs_[static_cast<std::size_t>(d)].persistent = true;
            npcs_[static_cast<std::size_t>(d)].state = NpcState::Follow;
        }
    }
    // two villagers stand by the well and offer treats
    {
        const glm::vec2 c = landmark("Hillside Village");
        for (int i = 0; i < 2; ++i) {
            const int idx = spawn(Species::Person, freeSpot(c + glm::vec2(4.0f * static_cast<float>(i) - 2.0f, 5.0f), 3.0f), world,
                                  i == 0 ? "person_woman" : "person_farmer");
            npcs_[static_cast<std::size_t>(idx)].persistent = true;
            npcs_[static_cast<std::size_t>(idx)].anchor = c;
            npcs_[static_cast<std::size_t>(idx)].anchorRadius = 12.0f;
            npcs_[static_cast<std::size_t>(idx)].state = NpcState::Idle;
        }
    }
}

int NpcSystem::countActive(Species s) const {
    return static_cast<int>(std::count_if(npcs_.begin(), npcs_.end(), [s](const Npc& n) { return n.active && n.species == s; }));
}

glm::vec2 NpcSystem::flockCenter(int group) const {
    glm::vec2 sum(0.0f);
    int count = 0;
    for (const Npc& n : npcs_) {
        if (n.group == group && n.active) {
            sum += n.position;
            ++count;
        }
    }
    return count ? sum / static_cast<float>(count) : glm::vec2(0.0f);
}

int NpcSystem::offeringNear(glm::vec2 p, float radius) const {
    int best = -1;
    float bestD = radius;
    for (std::size_t i = 0; i < npcs_.size(); ++i) {
        const Npc& n = npcs_[i];
        if (n.species != Species::Person || n.offer < 0.6f) continue;
        const float d = glm::length(n.position + forwardOf(n.heading) * 0.6f - p);
        if (d < bestD) {
            bestD = d;
            best = static_cast<int>(i);
        }
    }
    return best;
}

void NpcSystem::spawnAmbient(const Horse& horse, const World& world, float hours) {
    const glm::vec2 hp = horse.position();
    const bool dusk = hours < 7.5f || hours > 18.0f;
    struct Want {
        Species s;
        int count;
        const char* model;
    };
    const std::array<Want, 4> wants{{{Species::Deer, 7, "deer"}, {Species::Rabbit, 8, "rabbit"},
                                     {Species::Bird, 16, "bird"}, {Species::Fox, dusk ? 2 : 1, "fox"}}};
    for (const Want& w : wants) {
        int near = 0;
        for (const Npc& n : npcs_) {
            if (n.active && n.species == w.s && glm::length(n.position - hp) < 220.0f) ++near;
        }
        if (near >= w.count) continue;
        for (int tries = 0; tries < 8; ++tries) {
            const float a = rng_.range(0.0f, kTau);
            const glm::vec2 p = hp + glm::vec2(std::cos(a), std::sin(a)) * rng_.range(70.0f, 170.0f);
            if (!world.terrain().inside(p, 130.0f) || world.waterDepth(p) > 0.0f || world.blocked(p, 0.5f)) continue;
            const float f = world.forest(p);
            if (w.s == Species::Deer && f < 0.1f && rng_.chance(0.7f)) continue;
            if (w.s == Species::Rabbit && f > 0.4f) continue;
            if (w.s == Species::Bird) {
                const int g = nextGroup_++;
                for (int k = 0; k < 8; ++k) {
                    const int idx = spawn(Species::Bird, p + rng_.inDisc() * 3.0f, world, "bird");
                    npcs_[static_cast<std::size_t>(idx)].group = g;
                    npcs_[static_cast<std::size_t>(idx)].state = NpcState::Graze;
                }
            } else {
                const int count = w.s == Species::Deer ? rng_.rangeInt(2, 3) : 1;
                const int g = nextGroup_++;
                for (int k = 0; k < count; ++k) {
                    const int idx = spawn(w.s, p + rng_.inDisc() * 4.0f, world, w.model);
                    npcs_[static_cast<std::size_t>(idx)].group = g;
                    if (w.s == Species::Deer && k == count - 1 && count > 2) npcs_[static_cast<std::size_t>(idx)].scale *= 0.7f;  // a fawn
                }
            }
            break;
        }
    }
}

void NpcSystem::update(float dt, const Horse& horse, bool horseEating, const World& world, NpcEvents& events, float hours) {
    spawnTimer_ -= dt;
    if (spawnTimer_ <= 0.0f) {
        spawnTimer_ = 1.5f;
        spawnAmbient(horse, world, hours);
        // despawn ambient creatures far behind
        for (Npc& n : npcs_) {
            if (!n.persistent && glm::length(n.position - horse.position()) > 300.0f) n.active = false;
        }
        npcs_.erase(std::remove_if(npcs_.begin(), npcs_.end(), [](const Npc& n) { return !n.active; }), npcs_.end());
        // fix up dog owners after erasing (owners are persistent, so indices only shift)
    }
    companions_ = 0;
    for (Npc& n : npcs_) {
        if (glm::length(n.position - horse.position()) > 420.0f && !n.persistent) continue;
        updateNpc(n, dt, horse, horseEating, world, events);
        if (n.species == Species::WildHorse && n.state == NpcState::Follow) ++companions_;
    }
    callTimer_ -= dt;
    if (callTimer_ <= 0.0f) {
        callTimer_ = rng_.range(4.0f, 9.0f);
        // a random nearby animal calls out
        std::vector<const Npc*> near;
        for (const Npc& n : npcs_) {
            if (glm::length(n.position - horse.position()) < 45.0f &&
                (n.species == Species::Sheep || n.species == Species::Cow || n.species == Species::WildHorse ||
                 n.species == Species::Bird || n.species == Species::Dog)) {
                near.push_back(&n);
            }
        }
        if (!near.empty()) {
            const Npc* n = near[static_cast<std::size_t>(rng_.rangeInt(0, static_cast<int>(near.size()) - 1))];
            events.calls.emplace_back(n->position.x, n->y + 1.0f, n->position.y);
            events.callSpecies.push_back(n->species);
        }
    }
}

void NpcSystem::updateNpc(Npc& n, float dt, const Horse& horse, bool horseEating, const World& world, NpcEvents& events) {
    const SpeciesTraits& tr = traits(n.species);
    const glm::vec2 toHorse = horse.position() - n.position;
    const float dist = glm::length(toHorse);
    const float horseSpeed = horse.speed();
    const bool threatening = horseSpeed > 3.0f || horse.rearAmount() > 0.3f;
    n.timer -= dt;
    n.treatCooldown = std::max(0.0f, n.treatCooldown - dt);

    // look at the horse when it is close
    const float lookTarget = dist < 14.0f ? std::clamp(wrapAngle(headingOf(toHorse) - n.heading), -1.0f, 1.0f) : 0.0f;
    n.lookYaw += (lookTarget - n.lookYaw) * damp(3.0f, dt);
    n.alert += ((dist < tr.fleeRadius * 1.5f || dist < 10.0f ? 1.0f : 0.0f) - n.alert) * damp(2.0f, dt);

    switch (n.species) {
        case Species::Deer:
        case Species::Rabbit:
        case Species::Fox: {
            const float fleeR = tr.fleeRadius * (threatening ? 1.0f : 0.45f);
            if (dist < fleeR && n.state != NpcState::Flee) {
                n.state = NpcState::Flee;
                n.timer = rng_.range(4.0f, 7.0f);
                events.fled.emplace_back(n.position.x, n.y, n.position.y);
            }
            if (n.state == NpcState::Flee) {
                const glm::vec2 away = safeNormalize(-toHorse);
                n.targetHeading = headingOf(away) + 0.4f * std::sin(n.seed + n.timer * 1.3f);
                n.targetSpeed = tr.runSpeed;
                if (n.timer <= 0.0f && dist > fleeR * 1.6f) {
                    n.state = NpcState::Graze;
                    n.timer = rng_.range(3.0f, 8.0f);
                }
            } else if (n.timer <= 0.0f) {
                n.state = n.state == NpcState::Graze ? NpcState::Wander : NpcState::Graze;
                n.timer = n.state == NpcState::Graze ? rng_.range(4.0f, 12.0f) : rng_.range(2.0f, 6.0f);
                n.targetHeading = n.heading + rng_.range(-1.5f, 1.5f);
            }
            if (n.state == NpcState::Wander) n.targetSpeed = tr.walkSpeed * (n.species == Species::Rabbit ? 2.5f : 1.0f);
            if (n.state == NpcState::Graze) n.targetSpeed = 0.0f;
            n.graze += ((n.state == NpcState::Graze ? 1.0f : 0.0f) * (1.0f - n.alert) - n.graze) * damp(2.0f, dt);
            break;
        }
        case Species::Sheep:
        case Species::Cow: {
            const glm::vec2 home = n.group >= 0 ? flockCenter(n.group) : n.anchor;
            const bool scared = n.species == Species::Sheep && threatening && dist < tr.fleeRadius;
            if (scared) {
                n.targetHeading = headingOf(safeNormalize(-toHorse));
                n.targetSpeed = tr.runSpeed;
                n.state = NpcState::Flee;
                n.timer = 2.0f;
            } else if (n.timer <= 0.0f) {
                n.state = rng_.chance(0.6f) ? NpcState::Graze : NpcState::Wander;
                n.timer = rng_.range(3.0f, 9.0f);
                glm::vec2 dir = forwardOf(n.heading + rng_.range(-1.2f, 1.2f));
                // stay near the flock and the pasture
                const glm::vec2 toHome = home - n.position;
                if (glm::length(toHome) > 5.0f) dir = safeNormalize(dir + safeNormalize(toHome) * 1.5f);
                if (glm::length(n.anchor - n.position) > n.anchorRadius) dir = safeNormalize(n.anchor - n.position);
                n.targetHeading = headingOf(dir);
            }
            if (!scared) n.targetSpeed = n.state == NpcState::Wander ? tr.walkSpeed : 0.0f;
            if (dist < 2.2f) {  // step aside
                n.targetHeading = headingOf(safeNormalize(-toHorse));
                n.targetSpeed = tr.walkSpeed * 1.5f;
            }
            n.graze += ((n.state == NpcState::Graze ? 1.0f : 0.0f) - n.graze) * damp(2.0f, dt);
            break;
        }
        case Species::WildHorse: {
            const glm::vec2 center = flockCenter(n.group);
            const bool near = dist < 32.0f;
            if (near && horseSpeed > 5.0f) {
                // run with the player
                n.state = NpcState::Follow;
                n.timer = 8.0f;
                const glm::vec2 slot = horse.position() + glm::vec2(std::sin(n.seed) * 9.0f, std::cos(n.seed * 1.7f) * 9.0f);
                const glm::vec2 dir = safeNormalize(forwardOf(horse.heading()) * 2.0f + (slot - n.position) * 0.15f);
                n.targetHeading = headingOf(dir);
                n.targetSpeed = std::min(horseSpeed * (1.0f + 0.05f * std::sin(n.seed)), tr.runSpeed) +
                                std::clamp(glm::dot(slot - n.position, forwardOf(horse.heading())) * 0.3f, -2.0f, 2.0f);
            } else if (n.state == NpcState::Follow && n.timer > 0.0f && dist < 60.0f) {
                // trail along behind the player at a walk
                const glm::vec2 slot = horse.position() - forwardOf(horse.heading()) * 6.0f +
                                       glm::vec2(std::sin(n.seed) * 6.0f, std::cos(n.seed * 1.7f) * 6.0f);
                const glm::vec2 d = slot - n.position;
                n.targetHeading = glm::length(d) > 1.0f ? headingOf(d) : n.targetHeading;
                n.targetSpeed = std::clamp(glm::length(d) * 0.5f, 0.0f, 4.5f);
                if (horseSpeed > 0.5f || glm::length(d) > 3.0f) n.timer = std::max(n.timer, 3.0f);
                n.graze += ((glm::length(d) < 2.0f ? 1.0f : 0.0f) - n.graze) * damp(1.5f, dt);
            } else {
                if (n.state == NpcState::Follow) n.state = NpcState::Graze;
                if (n.timer <= 0.0f) {
                    n.state = rng_.chance(0.65f) ? NpcState::Graze : NpcState::Wander;
                    n.timer = rng_.range(4.0f, 12.0f);
                    glm::vec2 dir = forwardOf(n.heading + rng_.range(-1.0f, 1.0f));
                    if (glm::length(center - n.position) > 10.0f) dir = safeNormalize(dir + safeNormalize(center - n.position));
                    if (glm::length(n.anchor - n.position) > n.anchorRadius) dir = safeNormalize(n.anchor - n.position);
                    n.targetHeading = headingOf(dir);
                }
                n.targetSpeed = n.state == NpcState::Wander ? tr.walkSpeed : 0.0f;
                n.graze += ((n.state == NpcState::Graze ? 1.0f : 0.0f) - n.graze) * damp(1.5f, dt);
                // a calm visitor makes friends
                if (dist < 8.0f && horseSpeed < 1.0f && horseEating && n.state != NpcState::Follow) {
                    n.state = NpcState::Follow;
                    n.timer = 30.0f;
                    events.herdJoined = true;
                }
            }
            if (n.state == NpcState::Follow) n.anchor = horse.position();
            break;
        }
        case Species::Person: {
            const bool calm = horseSpeed < 2.0f;
            if (dist < 7.0f && calm && n.state != NpcState::Offer && n.state != NpcState::Greet) {
                n.state = NpcState::Greet;
                n.timer = 2.5f;
                events.greeted.emplace_back(n.position.x, n.y + 1.6f, n.position.y);
            }
            if (n.state == NpcState::Greet) {
                n.targetSpeed = 0.0f;
                n.targetHeading = headingOf(toHorse);
                if (n.timer <= 0.0f) {
                    if (n.treatCooldown <= 0.0f && dist < 9.0f) {
                        n.state = NpcState::Offer;
                        n.timer = 14.0f;
                    } else {
                        n.state = n.trail >= 0 ? NpcState::Travel : NpcState::Idle;
                    }
                }
            } else if (n.state == NpcState::Offer) {
                n.targetSpeed = 0.0f;
                n.targetHeading = headingOf(toHorse);
                if (horseEating && glm::length(n.position + forwardOf(n.heading) * 0.6f - horse.muzzle()) < kTreatReach) {
                    events.treatEaten = true;
                    events.treatPos = {n.position.x, n.y + 1.1f, n.position.y};
                    n.treatCooldown = 90.0f;
                    n.state = NpcState::Greet;
                    n.timer = 2.0f;
                } else if (n.timer <= 0.0f || dist > 16.0f) {
                    n.state = n.trail >= 0 ? NpcState::Travel : NpcState::Idle;
                }
            } else if (n.state == NpcState::Travel && n.trail >= 0) {
                const Path& path = world.trails()[static_cast<std::size_t>(n.trail)];
                const auto count = static_cast<int>(path.points.size());
                int target = std::clamp(static_cast<int>(n.trailT) + n.trailDir, 0, count - 1);
                const glm::vec2 goal = path.points[static_cast<std::size_t>(target)];
                if (glm::length(goal - n.position) < 1.5f) {
                    n.trailT = static_cast<float>(target);
                    if (target == 0 || target == count - 1) {
                        n.trailDir = -n.trailDir;
                        n.state = NpcState::Idle;
                        n.timer = rng_.range(8.0f, 20.0f);
                    }
                }
                n.targetHeading = headingOf(goal - n.position);
                n.targetSpeed = tr.walkSpeed * (n.model == "person_child" ? 0.9f : 1.0f);
                if (n.timer <= 0.0f && rng_.chance(0.003f)) {
                    n.state = NpcState::Idle;
                    n.timer = rng_.range(3.0f, 8.0f);
                }
            } else {  // idle
                n.targetSpeed = 0.0f;
                if (n.timer <= 0.0f) {
                    if (n.trail >= 0) {
                        n.state = NpcState::Travel;
                    } else {
                        n.timer = rng_.range(5.0f, 12.0f);
                        n.targetHeading = n.heading + rng_.range(-1.5f, 1.5f);
                    }
                }
            }
            n.wave += ((n.state == NpcState::Greet ? 1.0f : 0.0f) - n.wave) * damp(5.0f, dt);
            n.offer += ((n.state == NpcState::Offer ? 1.0f : 0.0f) - n.offer) * damp(4.0f, dt);
            break;
        }
        case Species::Dog: {
            if (n.owner >= 0 && n.owner < static_cast<int>(npcs_.size())) {
                const Npc& o = npcs_[static_cast<std::size_t>(n.owner)];
                const glm::vec2 slot = o.position + forwardOf(o.heading + 1.6f) * 1.6f + forwardOf(o.heading) * 1.0f;
                const glm::vec2 d = slot - n.position;
                const float len = glm::length(d);
                n.targetHeading = len > 0.5f ? headingOf(d) : o.heading;
                n.targetSpeed = std::clamp(len * 1.2f, 0.0f, tr.runSpeed);
                if (dist < 9.0f && horseSpeed > 4.0f && n.timer <= 0.0f) {
                    events.barks.emplace_back(n.position.x, n.y + 0.5f, n.position.y);
                    n.timer = 1.5f;
                }
            }
            break;
        }
        case Species::Bird: {
            if (n.state != NpcState::Fly && dist < tr.fleeRadius * (threatening ? 1.4f : 0.7f)) {
                // the whole flock takes off
                for (Npc& o : npcs_) {
                    if (o.group == n.group && o.species == Species::Bird && o.state != NpcState::Fly) {
                        o.state = NpcState::Fly;
                        o.timer = rng_.range(9.0f, 15.0f);
                        o.targetHeading = headingOf(safeNormalize(-toHorse)) + rng_.range(-0.3f, 0.3f);
                    }
                }
                events.birdsUp.emplace_back(n.position.x, n.y, n.position.y);
            }
            if (n.state == NpcState::Fly) {
                n.targetSpeed = tr.runSpeed;
                n.altitude += (std::min(n.timer, 6.0f) * 3.0f + 2.0f - n.altitude) * damp(0.8f, dt);
                n.flap += dt * 14.0f;
                n.targetHeading += std::sin(n.seed + n.timer) * 0.6f * dt;
                if (n.timer <= 0.0f) {
                    n.state = NpcState::Land;
                }
            } else if (n.state == NpcState::Land) {
                n.targetSpeed = tr.runSpeed * 0.5f;
                n.altitude = std::max(0.0f, n.altitude - 4.0f * dt);
                n.flap += dt * 9.0f;
                if (n.altitude <= 0.01f) {
                    n.state = NpcState::Graze;
                    n.timer = rng_.range(2.0f, 5.0f);
                }
            } else {
                n.altitude = 0.0f;
                n.flap = 0.0f;
                if (n.timer <= 0.0f) {
                    n.timer = rng_.range(0.5f, 2.5f);
                    n.targetHeading = n.heading + rng_.range(-2.0f, 2.0f);
                    n.state = rng_.chance(0.5f) ? NpcState::Wander : NpcState::Graze;
                }
                n.targetSpeed = n.state == NpcState::Wander ? tr.walkSpeed : 0.0f;
                n.graze = n.state == NpcState::Graze ? 0.5f + 0.5f * std::sin(n.seed + n.timer * 9.0f) : 0.0f;
            }
            break;
        }
        default: break;
    }
    moveNpc(n, dt, world);
}

void NpcSystem::moveNpc(Npc& n, float dt, const World& world) {
    const SpeciesTraits& tr = traits(n.species);
    const float accel = n.targetSpeed > n.speed ? 4.0f : 6.0f;
    n.speed += std::clamp(n.targetSpeed - n.speed, -accel * dt, accel * dt);
    const float turn = (n.speed > tr.walkSpeed * 2.0f ? 2.6f : 2.0f) * dt;
    n.heading = approachAngle(n.heading, n.targetHeading, turn);
    glm::vec2 next = n.position + forwardOf(n.heading) * n.speed * dt;
    const bool flying = n.species == Species::Bird && n.altitude > 0.5f;
    if (!flying) {
        if (world.waterDepth(next) > 0.25f) {
            next = n.position;
            n.targetHeading = n.heading + kPi * 0.7f;
            n.speed *= 0.5f;
        }
        world.resolveCollision(next, tr.radius * n.scale);
    }
    const float limit = world.playRadius();
    if (std::abs(next.x) > limit || std::abs(next.y) > limit) {
        next = glm::clamp(next, glm::vec2(-limit), glm::vec2(limit));
        n.targetHeading = headingOf(-next);
    }
    n.position = next;
    const float ground = world.height(n.position);
    n.y += (ground + n.altitude - n.y) * damp(14.0f, dt);
    if (std::abs(n.y - ground - n.altitude) > 2.0f) n.y = ground + n.altitude;
    // stride phase and gait
    n.gait += (gaitFromSpeed(n.speed, tr.walkSpeed) - n.gait) * damp(6.0f, dt);
    const float strideHz = n.speed < 0.05f ? 0.0f : std::max(0.6f, n.speed / (tr.stride * n.scale * (1.0f + 0.35f * std::min(n.gait, 4.0f))));
    n.phase += strideHz * dt;
    n.phase -= std::floor(n.phase);
}

}  // namespace ashwa
