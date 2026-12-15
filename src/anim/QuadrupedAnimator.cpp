#include "anim/QuadrupedAnimator.h"

#include <algorithm>
#include <cmath>

#include <glm/gtc/matrix_transform.hpp>

namespace ashwa {
namespace {

constexpr float kPi = 3.14159265f;
const glm::vec3 kLateral{1.0f, 0.0f, 0.0f};   // rotating + about it swings a hanging leg backward
const glm::vec3 kUp{0.0f, 1.0f, 0.0f};
const glm::vec3 kForward{0.0f, 0.0f, 1.0f};

float smooth(float t) { return t * t * (3.0f - 2.0f * t); }

/// One gait's footfall pattern: phase offset per leg (LF, RF, LH, RH), duty factor and
/// joint amplitudes.
struct GaitDef {
    float offset[4];
    float duty;
    float swingFront, swingHind;
    float knee, hock, fetlock;
    float bob, pitch, spine, neckNod;
    int bobPerStride;
};

constexpr GaitDef kGaits[5] = {
    // stand
    {{0, 0, 0, 0}, 1.0f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2},
    // walk: four-beat lateral sequence LH, LF, RH, RF
    {{0.25f, 0.75f, 0.0f, 0.5f}, 0.64f, 0.26f, 0.24f, 0.95f, 0.75f, 0.85f, 0.012f, 0.012f, 0.0f, 0.055f, 2},
    // trot: diagonal pairs
    {{0.0f, 0.5f, 0.5f, 0.0f}, 0.42f, 0.34f, 0.32f, 1.35f, 1.0f, 1.15f, 0.035f, 0.01f, 0.0f, 0.02f, 2},
    // canter (left lead): RH, then LH + RF, then LF
    {{0.56f, 0.30f, 0.30f, 0.0f}, 0.38f, 0.46f, 0.40f, 1.4f, 1.05f, 1.2f, 0.05f, 0.04f, 0.03f, 0.06f, 1},
    // gallop (transverse, left lead)
    {{0.58f, 0.46f, 0.12f, 0.0f}, 0.30f, 0.56f, 0.48f, 1.5f, 1.15f, 1.25f, 0.06f, 0.035f, 0.06f, 0.07f, 1},
};

}  // namespace

QuadrupedAnimator::QuadrupedAnimator(const Skeleton& skeleton) : skeleton_(&skeleton) {
    const auto f = [&](const char* n) { return skeleton.find(n); };
    root_ = f("root");
    spineF_ = f("spine_f");
    spineR_ = f("spine_r");
    neck1_ = f("neck1");
    neck2_ = f("neck2");
    head_ = f("head");
    earL_ = f("ear_L");
    earR_ = f("ear_R");
    tail_ = {f("tail1"), f("tail2"), f("tail3"), f("tail4")};
    legs_[0] = {f("scap_L"), f("uarm_L"), f("farm_L"), f("fcan_L"), true};
    legs_[1] = {f("scap_R"), f("uarm_R"), f("farm_R"), f("fcan_R"), true};
    legs_[2] = {f("thigh_L"), f("shin_L"), f("hcan_L"), f("hpas_L"), false};
    legs_[3] = {f("thigh_R"), f("shin_R"), f("hcan_R"), f("hpas_R"), false};
    // feet: fetlock joints are the pastern bones
    if (int p = f("fpas_L"); p >= 0) legs_[0].foot = p;
    if (int p = f("fpas_R"); p >= 0) legs_[1].foot = p;
    if (int p = f("hpas_L"); p >= 0) legs_[2].foot = p;
    if (int p = f("hpas_R"); p >= 0) legs_[3].foot = p;
    legs_[0].lower = f("fcan_L");
    legs_[1].lower = f("fcan_R");
    legs_[2].lower = f("hcan_L");
    legs_[3].lower = f("hcan_R");
    legs_[0].upper = f("farm_L");
    legs_[1].upper = f("farm_R");
    legs_[2].upper = f("shin_L");
    legs_[3].upper = f("shin_R");
    if (root_ >= 0) size_ = std::max(0.2f, skeleton.restPosition(root_).y);
    const int hl = f("hpas_L"), hr = f("hpas_R");
    if (hl >= 0 && hr >= 0) {
        hindPivot_ = 0.5f * (skeleton.restPosition(hl) + skeleton.restPosition(hr));
        hindPivot_.y = 0.0f;
    }
}

QuadrupedAnimator::Body QuadrupedAnimator::gaitBody(int gait, float phase) const {
    const GaitDef& g = kGaits[gait];
    Body b;
    if (gait == 0) return b;
    for (int i = 0; i < 4; ++i) {
        float ph = phase + g.offset[i];
        ph -= std::floor(ph);
        const bool front = i < 2;
        const float amp = front ? g.swingFront : g.swingHind;
        LegAngles& a = b.legs[static_cast<std::size_t>(i)];
        if (ph < g.duty) {
            const float u = ph / g.duty;
            a.swing = amp * (1.0f - 2.0f * u);              // planted: the body passes over the hoof
            a.fetlock = -0.22f * std::sin(kPi * u) * (0.5f + amp);  // fetlock sinks under load
        } else {
            const float u = (ph - g.duty) / (1.0f - g.duty);
            a.swing = amp * (-1.0f + 2.0f * smooth(u));
            const float lift = std::pow(std::sin(kPi * u), 1.2f);
            a.knee = (front ? g.knee : g.hock) * lift;
            a.upper = 0.35f * a.knee;
            a.fetlock = g.fetlock * std::sin(kPi * std::min(1.0f, u * 1.25f));
        }
    }
    const float bobPhase = phase * 2.0f * kPi * static_cast<float>(g.bobPerStride);
    b.bob = -g.bob * std::cos(bobPhase);
    b.pitch = g.pitch * std::sin(phase * 2.0f * kPi);
    b.spineFlex = g.spine * std::sin(phase * 2.0f * kPi + 0.6f);
    b.neck = g.neckNod * std::sin(bobPhase + 0.8f);
    b.head = -0.5f * g.neckNod * std::sin(bobPhase + 0.8f);
    return b;
}

void QuadrupedAnimator::evaluate(const LocomotionState& s, Pose& pose) const {
    const Skeleton& sk = *skeleton_;
    pose.reset(sk.size());

    // blend the two neighbouring gaits
    const float gc = std::clamp(s.gait, 0.0f, 4.0f);
    const int lo = std::min(static_cast<int>(gc), 3);
    const float t = gc - static_cast<float>(lo);
    Body a = gaitBody(lo, s.phase);
    Body b = gaitBody(lo + 1, s.phase);
    // the walk fades in from standing by amplitude rather than by blending a still pose
    if (lo == 0) {
        b = gaitBody(1, s.phase);
        const float k = smooth(std::min(1.0f, t * 1.4f));
        for (auto& l : b.legs) l = {l.swing * k, l.upper * k, l.knee * k, l.fetlock * k};
        b.bob *= k;
        b.neck *= k;
        b.head *= k;
        a = b;
    }
    Body m;
    for (std::size_t i = 0; i < 4; ++i) {
        m.legs[i].swing = glm::mix(a.legs[i].swing, b.legs[i].swing, t);
        m.legs[i].upper = glm::mix(a.legs[i].upper, b.legs[i].upper, t);
        m.legs[i].knee = glm::mix(a.legs[i].knee, b.legs[i].knee, t);
        m.legs[i].fetlock = glm::mix(a.legs[i].fetlock, b.legs[i].fetlock, t);
    }
    m.bob = glm::mix(a.bob, b.bob, t);
    m.pitch = glm::mix(a.pitch, b.pitch, t);
    m.spineFlex = glm::mix(a.spineFlex, b.spineFlex, t);
    m.neck = glm::mix(a.neck, b.neck, t);
    m.head = glm::mix(a.head, b.head, t);

    // bounding (rabbits): front pair and hind pair move together
    if (s.hop > 0.0f) {
        for (std::size_t i = 0; i < 4; ++i) {
            const float ph = s.phase + (i < 2 ? 0.5f : 0.0f);
            const float u = ph - std::floor(ph);
            const float sw = 0.7f * std::sin(u * 2.0f * kPi);
            const float k = std::max(0.0f, std::sin(u * 2.0f * kPi + 1.2f)) * 1.2f;
            m.legs[i] = {glm::mix(m.legs[i].swing, sw, s.hop), glm::mix(m.legs[i].upper, k * 0.3f, s.hop),
                         glm::mix(m.legs[i].knee, k, s.hop), glm::mix(m.legs[i].fetlock, k * 0.5f, s.hop)};
        }
        m.pitch = glm::mix(m.pitch, 0.18f * std::sin(s.phase * 2.0f * kPi), s.hop);
        m.bob = glm::mix(m.bob, 0.25f * size_ * std::max(0.0f, std::sin(s.phase * 2.0f * kPi)), s.hop);
    }

    // airborne: tuck the legs, pitch with the arc
    if (s.airborne) {
        const float k = std::min(1.0f, s.airTime * 6.0f);
        for (std::size_t i = 0; i < 4; ++i) {
            const bool front = i < 2;
            m.legs[i] = {glm::mix(m.legs[i].swing, front ? 0.55f : -0.35f, k), glm::mix(m.legs[i].upper, 0.4f, k),
                         glm::mix(m.legs[i].knee, front ? 1.7f : 1.2f, k), glm::mix(m.legs[i].fetlock, 1.0f, k)};
        }
        m.pitch = 0.22f * std::cos(std::min(1.0f, s.airTime / 0.75f) * kPi);
    }

    // ---- legs --------------------------------------------------------------------------
    const float graze = smooth(std::clamp(s.graze, 0.0f, 1.0f));
    for (std::size_t i = 0; i < 4; ++i) {
        const Leg& leg = legs_[i];
        LegAngles l = m.legs[i];
        // grazing stance: one foreleg forward
        if (i == 0) l.swing += 0.16f * graze;
        if (i == 1) l.swing -= 0.04f * graze;
        if (leg.front) {
            sk.rotateModelAxis(pose, leg.top, -l.swing * 0.75f, kLateral);
            sk.rotateModelAxis(pose, leg.upper, -l.upper * 0.9f - l.swing * 0.25f, kLateral);
            sk.rotateModelAxis(pose, leg.lower, l.knee, kLateral);
            sk.rotateModelAxis(pose, leg.foot, l.fetlock, kLateral);
        } else {
            sk.rotateModelAxis(pose, leg.top, -l.swing, kLateral);
            sk.rotateModelAxis(pose, leg.upper, l.upper * 0.8f, kLateral);
            sk.rotateModelAxis(pose, leg.lower, -l.knee, kLateral);
            sk.rotateModelAxis(pose, leg.foot, l.fetlock + 0.4f * l.knee, kLateral);
        }
    }

    // ---- body --------------------------------------------------------------------------
    const float speedT = std::clamp(s.speed / 12.0f, 0.0f, 1.0f);
    const float breath = 0.006f * std::sin(s.time * 1.7f + s.seed) * (1.0f - speedT);
    pose.rootOffset.y += m.bob * size_ / 1.4f + breath * size_;
    sk.rotateModelAxis(pose, root_, -m.pitch, kLateral);
    // lean into turns
    sk.rotateModelAxis(pose, root_, std::clamp(-s.turnRate * s.speed * 0.025f, -0.22f, 0.22f), kForward);
    sk.rotateModelAxis(pose, spineF_, m.spineFlex, kLateral);
    sk.rotateModelAxis(pose, spineR_, -m.spineFlex, kLateral);

    // rearing: pivot about the hind hooves
    if (s.rear > 0.0f) {
        const float r = smooth(s.rear);
        const float angle = 0.78f * r;
        sk.rotateModelAxis(pose, root_, -angle, kLateral);
        const glm::vec3 rootPos = root_ >= 0 ? sk.restPosition(root_) : glm::vec3(0.0f);
        const glm::mat4 rot = glm::rotate(glm::mat4(1.0f), -angle, kLateral);
        const glm::vec3 rel = hindPivot_ - rootPos;
        const glm::vec3 moved = glm::vec3(rot * glm::vec4(rel, 0.0f));
        pose.rootOffset += rel - moved;
        // hind legs stay under the body, forelegs paw the air
        for (std::size_t i = 2; i < 4; ++i) {
            sk.rotateModelAxis(pose, legs_[i].top, angle * 0.95f, kLateral);
            sk.rotateModelAxis(pose, legs_[i].lower, -0.25f * r, kLateral);
        }
        const float paw = std::sin(s.time * 7.0f);
        for (std::size_t i = 0; i < 2; ++i) {
            const float side = i == 0 ? 1.0f : -1.0f;
            sk.rotateModelAxis(pose, legs_[i].top, -0.5f * r - 0.25f * r * paw * side, kLateral);
            sk.rotateModelAxis(pose, legs_[i].lower, (1.4f + 0.3f * paw * side) * r, kLateral);
        }
    }

    // ---- neck and head -----------------------------------------------------------------
    const float neighK = smooth(s.neigh);
    const float gallopK = std::clamp(s.gait - 2.5f, 0.0f, 1.5f) / 1.5f;
    const float chew = std::sin(s.chew * 2.0f * kPi) * graze;
    float neck1 = m.neck + 0.95f * graze - 0.28f * neighK + 0.18f * gallopK - 0.05f * s.alert;
    float neck2 = 0.6f * graze - 0.2f * neighK + 0.08f * gallopK - 0.1f * s.alert;
    float head = m.head + 0.38f * graze - 0.25f * neighK + 0.025f * chew + 0.06f * gallopK;
    // idle: occasional head shake / looking around
    const float idle = (1.0f - speedT) * (1.0f - graze);
    neck1 += idle * 0.04f * std::sin(s.time * 0.31f + s.seed * 3.0f);
    sk.rotateModelAxis(pose, neck1_, neck1, kLateral);
    sk.rotateModelAxis(pose, neck2_, neck2, kLateral);
    sk.rotateModelAxis(pose, head_, head + neighK * 0.12f * std::sin(s.time * 18.0f), kLateral);
    const float yaw = std::clamp(s.lookYaw, -0.9f, 0.9f) + std::clamp(s.turnRate * 0.18f, -0.35f, 0.35f) +
                      idle * 0.18f * std::sin(s.time * 0.23f + s.seed);
    sk.rotateModelAxis(pose, neck1_, yaw * 0.35f, kUp);
    sk.rotateModelAxis(pose, neck2_, yaw * 0.35f, kUp);
    sk.rotateModelAxis(pose, head_, yaw * 0.3f, kUp);

    // ---- ears --------------------------------------------------------------------------
    const float twitchL = std::pow(std::max(0.0f, std::sin(s.time * 0.9f + s.seed * 5.0f)), 30.0f);
    const float twitchR = std::pow(std::max(0.0f, std::sin(s.time * 0.77f + s.seed * 2.0f + 1.3f)), 30.0f);
    const float earBack = 0.55f * gallopK - 0.25f * s.alert;
    sk.rotateModelAxis(pose, earL_, earBack + 0.6f * twitchL, kLateral);
    sk.rotateModelAxis(pose, earR_, earBack + 0.6f * twitchR, kLateral);
    sk.rotateModelAxis(pose, earL_, 0.3f * twitchL, kUp);
    sk.rotateModelAxis(pose, earR_, -0.3f * twitchR, kUp);

    // ---- tail: swishes at rest, streams out at speed ------------------------------------
    const float swish = std::sin(s.time * 1.4f + s.seed) * 0.22f * (1.0f - speedT) +
                        std::pow(std::max(0.0f, std::sin(s.time * 0.43f + s.seed)), 12.0f) * 0.6f;
    for (std::size_t i = 0; i < 4; ++i) {
        const float lag = static_cast<float>(i) * 0.5f;
        const float sw = std::sin(s.time * 1.4f + s.seed - lag) * 0.22f * (1.0f - speedT) + (i == 0 ? swish * 0.3f : 0.0f);
        sk.rotateModelAxis(pose, tail_[i], sw, kUp);
        const float lift = (i == 0 ? 0.55f : 0.18f) * speedT + 0.05f * std::sin(s.phase * 2.0f * kPi - lag) * speedT;
        sk.rotateModelAxis(pose, tail_[i], lift, kLateral);
    }
}

}  // namespace ashwa
