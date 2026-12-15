#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "core/Random.h"

namespace ashwa {

class World;
class Horse;

enum class Species : std::uint8_t { Deer, Rabbit, Sheep, Cow, Fox, Dog, WildHorse, Person, Bird, Count };

enum class NpcState : std::uint8_t { Idle, Graze, Wander, Flee, Follow, Greet, Offer, Fly, Land, Travel };

/// Static traits per species.
struct SpeciesTraits {
    const char* name;
    float walkSpeed;
    float runSpeed;
    float fleeRadius;   // distance at which a moving horse startles it (0 = never flees)
    float radius;       // body radius for spacing
    float stride;       // metres per stride at walking pace
    float scale;
    bool quadruped;
};

const SpeciesTraits& traits(Species s);

struct Npc {
    Species species = Species::Deer;
    std::string model;          // .glb name
    glm::vec2 position{0.0f};
    float y = 0.0f;
    float heading = 0.0f;
    float speed = 0.0f;
    float targetSpeed = 0.0f;
    float targetHeading = 0.0f;
    NpcState state = NpcState::Idle;
    float timer = 0.0f;
    glm::vec2 anchor{0.0f};     // home position for herds
    float anchorRadius = 30.0f;
    int group = -1;             // herd / flock id
    bool persistent = false;    // never despawns (landmark herds, villagers)
    float scale = 1.0f;
    glm::vec4 tint{1.0f};
    float seed = 0.0f;
    float phase = 0.0f;
    float gait = 0.0f;          // continuous gait for quadruped animation
    float graze = 0.0f;
    float alert = 0.0f;
    float lookYaw = 0.0f;
    float wave = 0.0f;          // people: arm raised
    float offer = 0.0f;         // people: holding out a treat
    float treatCooldown = 0.0f;
    float altitude = 0.0f;      // birds: height above ground
    float flap = 0.0f;
    int trail = -1;             // people: trail index and progress
    float trailT = 0.0f;
    int trailDir = 1;
    int owner = -1;             // dogs follow a person
    bool active = true;
};

/// Things that happened to NPCs this step (sounds, HUD messages).
struct NpcEvents {
    std::vector<glm::vec3> fled;      // startled animals (position)
    std::vector<glm::vec3> birdsUp;   // a flock took off
    std::vector<glm::vec3> greeted;   // a person waved
    std::vector<glm::vec3> barks;
    std::vector<glm::vec3> calls;     // baa, moo, whinny...
    std::vector<Species> callSpecies;
    bool treatEaten = false;
    glm::vec3 treatPos{0.0f};
    bool herdJoined = false;
};

/// Spawns, despawns and drives every non-player creature and person.
/// How close the horse's muzzle must be to a villager's outstretched hand to take a treat.
inline constexpr float kTreatReach = 3.0f;

class NpcSystem {
public:
    explicit NpcSystem(std::uint64_t seed = 99);

    /// Places the persistent groups (flocks, herds, villagers) once per world.
    void populate(const World& world);
    void update(float dt, const Horse& horse, bool horseEating, const World& world, NpcEvents& events, float hours);

    const std::vector<Npc>& npcs() const { return npcs_; }
    std::vector<Npc>& npcs() { return npcs_; }
    /// Nearest person currently offering a treat within `radius`, or -1.
    int offeringNear(glm::vec2 p, float radius) const;
    int countActive(Species s) const;
    int companions() const { return companions_; }

private:
    void spawnAmbient(const Horse& horse, const World& world, float hours);
    int spawn(Species s, glm::vec2 p, const World& world, const std::string& model);
    void updateNpc(Npc& n, float dt, const Horse& horse, bool horseEating, const World& world, NpcEvents& events);
    void moveNpc(Npc& n, float dt, const World& world);
    glm::vec2 flockCenter(int group) const;

    std::vector<Npc> npcs_;
    Random rng_;
    float spawnTimer_ = 0.0f;
    int nextGroup_ = 0;
    int companions_ = 0;
    float callTimer_ = 3.0f;
};

}  // namespace ashwa
