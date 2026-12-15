#pragma once

#include <array>

#include <glm/glm.hpp>

#include "anim/Skeleton.h"

namespace ashwa {

/// Everything the procedural animation needs to know about a four-legged creature.
struct LocomotionState {
    float gait = 0.0f;       // 0 stand, 1 walk, 2 trot, 3 canter, 4 gallop (continuous)
    float phase = 0.0f;      // stride phase [0,1)
    float speed = 0.0f;      // m/s
    float turnRate = 0.0f;   // rad/s
    float graze = 0.0f;      // head down 0..1
    float chew = 0.0f;       // chewing phase (seconds-ish)
    bool airborne = false;
    float airTime = 0.0f;
    float rear = 0.0f;       // rearing 0..1
    float neigh = 0.0f;      // head toss 0..1
    float time = 0.0f;       // seconds, for idle motion
    float lookYaw = 0.0f;    // head turn toward something (radians, + = left)
    float alert = 0.0f;      // ears forward, head up 0..1
    float hop = 0.0f;        // 1 = bounding gait (rabbits): legs move in pairs
    float seed = 0.0f;       // per-individual variation
};

/// Turns a LocomotionState into a Pose for the shared quadruped rig (root, spine_f/r,
/// neck1/2, head, ear_L/R, tail1-4, scap/uarm/farm/fcan/fpas and thigh/shin/hcan/hpas
/// per side). Bones a model lacks are skipped, so deer, dogs and sheep reuse it.
class QuadrupedAnimator {
public:
    explicit QuadrupedAnimator(const Skeleton& skeleton);

    void evaluate(const LocomotionState& s, Pose& pose) const;
    const Skeleton& skeleton() const { return *skeleton_; }

private:
    struct Leg {
        int top = -1, upper = -1, lower = -1, foot = -1;
        bool front = true;
    };
    struct LegAngles {
        float swing = 0.0f, upper = 0.0f, knee = 0.0f, fetlock = 0.0f;
    };
    struct Body {
        std::array<LegAngles, 4> legs{};
        float bob = 0.0f, pitch = 0.0f, spineFlex = 0.0f, neck = 0.0f, head = 0.0f;
    };
    Body gaitBody(int gait, float phase) const;

    const Skeleton* skeleton_;
    std::array<Leg, 4> legs_;  // LF, RF, LH, RH
    int root_, spineF_, spineR_, neck1_, neck2_, head_, earL_, earR_;
    std::array<int, 4> tail_{};
    glm::vec3 hindPivot_{0.0f};
    float size_ = 1.0f;  // height of the root joint (scales motion)
};

}  // namespace ashwa
