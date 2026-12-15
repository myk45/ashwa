#pragma once

#include <cstdint>

#include <glm/glm.hpp>

#include "game/Breeds.h"

namespace ashwa {

class World;

enum class Gait : std::uint8_t { Stand, Walk, Trot, Canter, Gallop };
const char* gaitName(Gait g);

/// What the player (or the AI) wants this step. `move` is a world-space XZ direction whose
/// length (0..1) is the throttle.
struct HorseIntent {
    glm::vec2 move{0.0f};
    bool sprint = false;
    bool eat = false;     // held: graze
    bool jump = false;    // pressed
    bool rear = false;    // pressed: rear up and neigh
    bool neigh = false;   // pressed
    bool walk = false;    // held: limit to a walk
};

/// Events the presentation layer reacts to (sounds, particles, HUD).
struct HorseEvents {
    int hoofbeats = 0;        // footfalls this step
    bool jumped = false;
    bool landed = false;
    bool bite = false;        // took a mouthful
    float eaten = 0.0f;       // grass eaten this step (mouthfuls)
    bool neighed = false;
    bool reared = false;
    bool splashed = false;    // footfall in water
    bool snorted = false;
    bool bumped = false;      // ran into an obstacle
};

/// The player's horse: movement on the terrain, gaits, stamina, grazing and actions.
/// Pure simulation; HorseAnimator turns this state into a pose.
class Horse {
public:
    Horse() = default;
    Horse(const BreedInfo& breed, glm::vec2 position, float heading);

    void update(float dt, const HorseIntent& intent, World& world, HorseEvents& events);

    const BreedInfo& breed() const { return *breed_; }
    glm::vec2 position() const { return position_; }
    glm::vec3 position3() const { return {position_.x, y_, position_.y}; }
    float heading() const { return heading_; }
    glm::vec2 forward() const;
    float speed() const { return speed_; }
    float topSpeed() const;
    Gait gait() const { return gait_; }
    /// Continuous gait coordinate: 0 stand, 1 walk, 2 trot, 3 canter, 4 gallop.
    float gaitBlend() const { return gaitBlend_; }
    float stridePhase() const { return phase_; }
    float stamina() const { return stamina_; }
    float fullness() const { return fullness_; }
    bool grazing() const { return graze_ > 0.5f; }
    float grazeAmount() const { return graze_; }  // 0 head up .. 1 head down
    float chewPhase() const { return chew_; }
    bool airborne() const { return airborne_; }
    float airTime() const { return airTime_; }
    float rearAmount() const { return rear_; }
    float neighAmount() const { return neigh_; }
    float turnRate() const { return turnRate_; }
    float bodyPitch() const { return pitch_; }
    float bodyRoll() const { return roll_; }
    float waterDepth() const { return waterDepth_; }
    float totalEaten() const { return totalEaten_; }
    float distanceTravelled() const { return distance_; }
    /// World position of the muzzle (where bites happen).
    glm::vec2 muzzle() const;
    void setFullness(float f) { fullness_ = f; }
    void teleport(glm::vec2 p, float heading, const World& world);

    static constexpr float kWalkSpeed = 1.7f;
    static constexpr float kTrotSpeed = 3.9f;
    static constexpr float kCanterSpeed = 7.0f;
    static constexpr float kGallopSpeed = 12.5f;

private:
    void updateGait(float dt, HorseEvents& events);
    void updateGround(float dt, const World& world);

    const BreedInfo* breed_ = &kBreeds[0];
    glm::vec2 position_{0.0f};
    float y_ = 0.0f;
    float vy_ = 0.0f;
    float heading_ = 0.0f;
    float speed_ = 0.0f;
    float turnRate_ = 0.0f;
    Gait gait_ = Gait::Stand;
    float gaitBlend_ = 0.0f;
    float phase_ = 0.0f;
    float stamina_ = 1.0f;
    bool exhausted_ = false;
    float fullness_ = 0.35f;
    float graze_ = 0.0f;
    float biteTimer_ = 0.0f;
    float chew_ = 0.0f;
    bool airborne_ = false;
    float airTime_ = 0.0f;
    float rear_ = 0.0f;
    float rearTimer_ = 0.0f;
    float neigh_ = 0.0f;
    float neighTimer_ = 0.0f;
    float pitch_ = 0.0f;
    float roll_ = 0.0f;
    float waterDepth_ = 0.0f;
    float totalEaten_ = 0.0f;
    float distance_ = 0.0f;
    float snortTimer_ = 6.0f;
    int lastBeat_ = 0;
};

}  // namespace ashwa
