#include "anim/BipedAnimator.h"

#include <algorithm>
#include <cmath>

namespace ashwa {
namespace {
constexpr float kPi = 3.14159265f;
const glm::vec3 kX{1.0f, 0.0f, 0.0f};
const glm::vec3 kY{0.0f, 1.0f, 0.0f};
const glm::vec3 kZ{0.0f, 0.0f, 1.0f};
}  // namespace

BipedAnimator::BipedAnimator(const Skeleton& skeleton) : sk_(&skeleton) {
    const auto f = [&](const char* n) { return skeleton.find(n); };
    hips_ = f("hips");
    spine_ = f("spine");
    chest_ = f("chest");
    neck_ = f("neck");
    head_ = f("head");
    const char* sides[2] = {"L", "R"};
    for (int i = 0; i < 2; ++i) {
        const std::string s = sides[i];
        upperArm_[i] = f(("upperarm_" + s).c_str());
        foreArm_[i] = f(("forearm_" + s).c_str());
        thigh_[i] = f(("thigh_" + s).c_str());
        shin_[i] = f(("shin_" + s).c_str());
        foot_[i] = f(("foot_" + s).c_str());
    }
}

void BipedAnimator::evaluate(const BipedState& s, Pose& pose) const {
    const Skeleton& sk = *sk_;
    pose.reset(sk.size());
    const float walk = std::clamp(s.speed / 1.3f, 0.0f, 1.6f);
    const float run = std::clamp((s.speed - 1.8f) / 1.5f, 0.0f, 1.0f);
    const float ph = s.phase * 2.0f * kPi;
    for (int i = 0; i < 2; ++i) {
        const float side = i == 0 ? 1.0f : -1.0f;
        const float swing = std::sin(ph + (i == 0 ? 0.0f : kPi));
        const float lift = std::max(0.0f, std::sin(ph + (i == 0 ? 0.0f : kPi) + 1.4f));
        sk.rotateModelAxis(pose, thigh_[i], -swing * (0.42f + 0.25f * run) * std::min(walk, 1.0f), kX);
        sk.rotateModelAxis(pose, shin_[i], lift * (0.7f + 0.6f * run) * std::min(walk, 1.0f), kX);
        sk.rotateModelAxis(pose, foot_[i], -0.2f * lift * walk, kX);
        // arms swing against the legs
        const float armSwing = swing * (0.35f + 0.3f * run) * std::min(walk, 1.0f);
        sk.rotateModelAxis(pose, upperArm_[i], armSwing, kX);
        sk.rotateModelAxis(pose, foreArm_[i], -0.25f - 0.6f * run, kX);
        // arms rest slightly away from the body
        sk.rotateModelAxis(pose, upperArm_[i], side * 0.08f, kZ);
    }
    // the right arm waves or offers a treat
    const float wave = s.wave * (1.0f - s.offer);
    sk.rotateModelAxis(pose, upperArm_[1], -2.5f * wave - 1.25f * s.offer, kX);
    sk.rotateModelAxis(pose, upperArm_[1], -0.3f * wave, kZ);
    sk.rotateModelAxis(pose, foreArm_[1], wave * (0.4f * std::sin(s.time * 9.0f)), kZ);
    sk.rotateModelAxis(pose, foreArm_[1], -0.2f * s.offer, kX);

    const float bob = std::abs(std::sin(ph)) * 0.03f * std::min(walk, 1.0f);
    pose.rootOffset.y += bob - 0.015f * std::min(walk, 1.0f);
    const float breathe = 0.02f * std::sin(s.time * 1.6f + s.seed);
    sk.rotateModelAxis(pose, spine_, 0.05f * run + breathe * 0.5f + 0.15f * s.offer, kX);
    sk.rotateModelAxis(pose, chest_, std::sin(ph) * 0.12f * std::min(walk, 1.0f), kY);
    sk.rotateModelAxis(pose, hips_, -std::sin(ph) * 0.08f * std::min(walk, 1.0f), kY);
    const float look = std::clamp(s.lookYaw, -1.0f, 1.0f);
    sk.rotateModelAxis(pose, neck_, look * 0.4f, kY);
    sk.rotateModelAxis(pose, head_, look * 0.4f + 0.1f * std::sin(s.time * 0.4f + s.seed), kY);
    sk.rotateModelAxis(pose, head_, 0.1f * s.offer, kX);
}

BirdAnimator::BirdAnimator(const Skeleton& skeleton) : sk_(&skeleton) {
    body_ = skeleton.find("body");
    head_ = skeleton.find("head");
    wingL_ = skeleton.find("wing_L");
    wingR_ = skeleton.find("wing_R");
    tail_ = skeleton.find("tail");
}

void BirdAnimator::evaluate(const BirdState& s, Pose& pose) const {
    const Skeleton& sk = *sk_;
    pose.reset(sk.size());
    const float flap = std::sin(s.flap) * (0.9f * s.flying);
    const float folded = 1.0f - s.flying;
    sk.rotateModelAxis(pose, wingL_, -flap - folded * 0.2f, kZ);
    sk.rotateModelAxis(pose, wingR_, flap + folded * 0.2f, kZ);
    sk.rotateModelAxis(pose, body_, -0.15f * s.flying, kX);
    sk.rotateModelAxis(pose, head_, 0.9f * s.peck * (1.0f - s.flying), kX);
    sk.rotateModelAxis(pose, tail_, 0.2f * std::sin(s.time * 3.0f) * folded, kX);
}

}  // namespace ashwa
