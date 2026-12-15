#pragma once

#include "anim/Skeleton.h"

namespace ashwa {

struct BipedState {
    float phase = 0.0f;   // stride phase [0,1)
    float speed = 0.0f;   // m/s
    float wave = 0.0f;    // right arm raised and waving 0..1
    float offer = 0.0f;   // right arm held out with a treat 0..1
    float lookYaw = 0.0f;
    float time = 0.0f;
    float seed = 0.0f;
};

/// Walk cycle, idle sway, waving and offering for the human rig (hips, spine, chest, neck,
/// head, upperarm/forearm, thigh/shin/foot per side).
class BipedAnimator {
public:
    explicit BipedAnimator(const Skeleton& skeleton);
    void evaluate(const BipedState& s, Pose& pose) const;

private:
    const Skeleton* sk_;
    int hips_, spine_, chest_, neck_, head_;
    int upperArm_[2], foreArm_[2], thigh_[2], shin_[2], foot_[2];
};

struct BirdState {
    float flap = 0.0f;     // wing phase (radians-ish)
    float flying = 0.0f;   // 0 on the ground .. 1 in the air
    float peck = 0.0f;     // 0..1 head down
    float time = 0.0f;
};

/// Wing flaps, gliding and pecking for the bird rig (body, head, wing_L, wing_R, tail).
class BirdAnimator {
public:
    explicit BirdAnimator(const Skeleton& skeleton);
    void evaluate(const BirdState& s, Pose& pose) const;

private:
    const Skeleton* sk_;
    int body_, head_, wingL_, wingR_, tail_;
};

}  // namespace ashwa
