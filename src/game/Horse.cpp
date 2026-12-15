#include "game/Horse.h"

#include <algorithm>
#include <cmath>

#include "core/MathUtil.h"
#include "world/World.h"

namespace ashwa {
namespace {

constexpr float kGravity = 13.0f;

/// Footfalls per stride for each gait (stand, walk, trot, canter, gallop).
constexpr int kBeats[] = {1, 4, 2, 3, 4};
/// Stride frequency (Hz) at the reference speed of each gait.
constexpr float kStrideHz[] = {0.0f, 0.95f, 1.38f, 1.62f, 2.05f};

}  // namespace

const char* gaitName(Gait g) {
    switch (g) {
        case Gait::Stand: return "Standing";
        case Gait::Walk: return "Walk";
        case Gait::Trot: return "Trot";
        case Gait::Canter: return "Canter";
        case Gait::Gallop: return "Gallop";
    }
    return "";
}

Horse::Horse(const BreedInfo& breed, glm::vec2 position, float heading)
    : breed_(&breed), position_(position), heading_(heading) {}

glm::vec2 Horse::forward() const { return forwardOf(heading_); }

float Horse::topSpeed() const { return kGallopSpeed * breed_->speed; }

glm::vec2 Horse::muzzle() const { return position_ + forward() * (1.22f * breed_->scale); }

void Horse::teleport(glm::vec2 p, float heading, const World& world) {
    position_ = p;
    heading_ = heading;
    speed_ = 0.0f;
    y_ = world.height(p);
    vy_ = 0.0f;
    airborne_ = false;
}

void Horse::update(float dt, const HorseIntent& intent, World& world, HorseEvents& events) {
    const float scale = breed_->scale;
    const float speedMul = breed_->speed * (0.75f + 0.25f * scale);

    // ---- actions ---------------------------------------------------------------------------
    if (rearTimer_ > 0.0f) rearTimer_ -= dt;
    if (neighTimer_ > 0.0f) neighTimer_ -= dt;
    if (intent.rear && rearTimer_ <= 0.0f && !airborne_ && speed_ < 2.5f && graze_ < 0.3f) {
        rearTimer_ = 2.0f;
        neighTimer_ = 1.3f;
        events.reared = true;
        events.neighed = true;
    } else if (intent.neigh && neighTimer_ <= 0.0f) {
        neighTimer_ = 1.3f;
        events.neighed = true;
    }
    rear_ = std::clamp(rear_ + (rearTimer_ > 0.35f ? 2.2f : -2.6f) * dt, 0.0f, 1.0f);
    neigh_ = std::clamp(neigh_ + (neighTimer_ > 0.2f ? 4.0f : -3.0f) * dt, 0.0f, 1.0f);

    const bool wantsGraze = intent.eat && !airborne_ && rear_ < 0.05f && speed_ < 0.9f;
    graze_ = std::clamp(graze_ + (wantsGraze ? 1.25f : -2.2f) * dt, 0.0f, 1.0f);

    // ---- target speed ----------------------------------------------------------------------
    float throttle = std::min(glm::length(intent.move), 1.0f);
    if (intent.walk) throttle = std::min(throttle, 0.45f);
    if (stamina_ <= 0.02f) exhausted_ = true;
    if (exhausted_ && stamina_ > 0.35f) exhausted_ = false;
    float target = 0.0f;
    if (throttle > 0.05f && graze_ < 0.25f && rear_ < 0.05f) {
        if (intent.sprint && !intent.walk) {
            const float top = exhausted_ ? kCanterSpeed : kGallopSpeed;
            target = glm::mix(kTrotSpeed, top, throttle) * speedMul;
        } else if (throttle < 0.55f) {
            target = glm::mix(0.6f, 1.0f, throttle / 0.55f) * kWalkSpeed * speedMul;
        } else {
            target = glm::mix(kWalkSpeed * 1.05f, kTrotSpeed, (throttle - 0.55f) / 0.45f) * speedMul;
        }
    }
    waterDepth_ = world.waterDepth(position_);
    if (waterDepth_ > 0.05f) target *= std::max(0.35f, 1.0f - waterDepth_ * 0.7f);
    // slopes: slower uphill
    const glm::vec2 fwd = forward();
    const float ahead = world.height(position_ + fwd * 1.5f) - world.height(position_ - fwd * 1.5f);
    target *= std::clamp(1.0f - std::max(0.0f, ahead / 3.0f) * 0.9f, 0.35f, 1.0f);

    const float accel = (target > speed_ ? 3.2f + 1.2f * speed_ / kGallopSpeed : 7.5f) * breed_->agility;
    speed_ += std::clamp(target - speed_, -accel * dt, accel * dt);
    if (airborne_) speed_ = std::max(speed_, 0.0f);

    // ---- steering --------------------------------------------------------------------------
    float prevHeading = heading_;
    if (throttle > 0.05f && graze_ < 0.5f && rear_ < 0.2f) {
        const float want = headingOf(intent.move);
        const float diff = wrapAngle(want - heading_);
        const float speedT = std::clamp(speed_ / kGallopSpeed, 0.0f, 1.0f);
        float maxTurn = glm::mix(2.4f, 1.15f, speedT) * breed_->agility;
        if (std::abs(diff) > 2.2f && speed_ > 4.0f) speed_ -= 9.0f * dt;  // brake to turn around
        if (airborne_) maxTurn *= 0.25f;
        heading_ = approachAngle(heading_, want, maxTurn * dt);
    }
    const float rawTurn = wrapAngle(heading_ - prevHeading) / std::max(dt, 1e-4f);
    turnRate_ += (rawTurn - turnRate_) * damp(8.0f, dt);

    // ---- move ------------------------------------------------------------------------------
    glm::vec2 next = position_ + forward() * speed_ * dt;
    if (world.waterDepth(next) > 1.15f * scale && world.waterDepth(next) > waterDepth_) {
        next = position_;  // too deep: refuse to wade further
        speed_ *= 0.5f;
    }
    const glm::vec2 before = next;
    if (world.resolveCollision(next, 0.5f * scale)) {
        const float push = glm::length(next - before);
        if (push > 0.02f && speed_ > 5.0f) events.bumped = true;
        if (push > 0.005f) speed_ *= 1.0f - std::min(0.9f, push * 6.0f);
    }
    const float limit = world.playRadius();
    if (std::abs(next.x) > limit || std::abs(next.y) > limit) {
        next = glm::clamp(next, glm::vec2(-limit), glm::vec2(limit));
        speed_ *= 0.9f;
    }
    distance_ += glm::length(next - position_);
    position_ = next;

    // ---- jumping and ground ----------------------------------------------------------------
    if (intent.jump && !airborne_ && graze_ < 0.2f && rear_ < 0.1f && waterDepth_ < 0.5f) {
        vy_ = 4.0f + speed_ * 0.14f;
        airborne_ = true;
        airTime_ = 0.0f;
        events.jumped = true;
        stamina_ = std::max(0.0f, stamina_ - 0.04f);
    }
    updateGround(dt, world);
    if (airborne_) {
        airTime_ += dt;
        vy_ -= kGravity * dt;
        y_ += vy_ * dt;
        const float ground = world.height(position_);
        if (y_ <= ground && vy_ < 0.0f) {
            y_ = ground;
            vy_ = 0.0f;
            airborne_ = false;
            events.landed = true;
            events.hoofbeats += 2;
        }
    }

    updateGait(dt, events);

    // ---- stamina and appetite --------------------------------------------------------------
    const float g = gaitBlend_;
    float drain = 0.0f;
    if (g > 3.2f) drain = 0.085f;
    else if (g > 2.5f) drain = 0.02f;
    if (drain > 0.0f) {
        stamina_ -= drain / breed_->stamina * dt;
    } else {
        stamina_ += (speed_ < 0.3f ? 0.16f : 0.1f) * dt;
    }
    stamina_ = std::clamp(stamina_, 0.0f, 1.0f);
    fullness_ = std::max(0.0f, fullness_ - (0.0018f + 0.0035f * std::min(g, 4.0f) / 4.0f) * dt);

    // ---- grazing ---------------------------------------------------------------------------
    if (graze_ > 0.85f) {
        chew_ += dt * 2.4f;
        biteTimer_ -= dt;
        if (biteTimer_ <= 0.0f) {
            biteTimer_ = 0.85f;
            const float got = world.eat(muzzle(), 0.6f * scale, 0.4f);
            if (got > 0.01f) {
                events.bite = true;
                events.eaten += got;
                totalEaten_ += got;
                fullness_ = std::min(1.0f, fullness_ + got * 0.03f);
            }
        }
    } else {
        biteTimer_ = std::min(biteTimer_, 0.25f);
        if (graze_ < 0.1f) chew_ += dt * 1.2f * (chew_ - std::floor(chew_) > 0.02f ? 1.0f : 0.0f);
    }

    snortTimer_ -= dt;
    if (snortTimer_ <= 0.0f) {
        snortTimer_ = 9.0f + std::fmod(distance_ * 7.31f, 8.0f);
        if (speed_ < 0.5f && graze_ < 0.1f) events.snorted = true;
    }
}

void Horse::updateGround(float dt, const World& world) {
    const float scale = breed_->scale;
    const glm::vec2 fwd = forward();
    const glm::vec2 side{fwd.y, -fwd.x};
    const float front = world.height(position_ + fwd * 0.65f * scale);
    const float back = world.height(position_ - fwd * 0.65f * scale);
    const float left = world.height(position_ + side * 0.3f * scale);
    const float right = world.height(position_ - side * 0.3f * scale);
    const float targetPitch = std::atan2(front - back, 1.3f * scale);
    const float targetRoll = std::atan2(left - right, 0.6f * scale) * 0.5f;
    pitch_ += (targetPitch - pitch_) * damp(10.0f, dt);
    roll_ += (targetRoll - roll_) * damp(10.0f, dt);
    if (!airborne_) {
        const float ground = 0.5f * (front + back);
        // ride gently over bumps; snap down slopes faster than up
        y_ += (ground - y_) * damp(ground < y_ ? 30.0f : 22.0f, dt);
        if (std::abs(ground - y_) > 0.6f) y_ = ground;
    }
}

void Horse::updateGait(float dt, HorseEvents& events) {
    const float s = speed_ / breed_->speed / (0.75f + 0.25f * breed_->scale);
    // piecewise-linear gait coordinate
    float g;
    if (s < kWalkSpeed) g = s / kWalkSpeed;
    else if (s < kTrotSpeed) g = 1.0f + (s - kWalkSpeed) / (kTrotSpeed - kWalkSpeed);
    else if (s < kCanterSpeed) g = 2.0f + (s - kTrotSpeed) / (kCanterSpeed - kTrotSpeed);
    else g = 3.0f + std::min(1.0f, (s - kCanterSpeed) / (kGallopSpeed - kCanterSpeed));
    if (airborne_) g = gaitBlend_;
    gaitBlend_ += (g - gaitBlend_) * damp(6.0f, dt);

    // discrete gait with hysteresis (sound and HUD)
    const float gb = gaitBlend_;
    const auto current = static_cast<float>(static_cast<int>(gait_));
    if (gb > current + 0.62f || gb < current - 0.62f) gait_ = static_cast<Gait>(std::clamp(static_cast<int>(gb + 0.5f), 0, 4));
    if (gb < 0.08f) gait_ = Gait::Stand;

    const int lo = std::clamp(static_cast<int>(gb), 0, 3);
    const float t = std::clamp(gb - static_cast<float>(lo), 0.0f, 1.0f);
    float hz = glm::mix(kStrideHz[lo], kStrideHz[lo + 1], t);
    if (gb < 1.0f) hz = kStrideHz[1] * std::max(gb, 0.0f);
    hz *= 1.0f / std::sqrt(breed_->scale);
    if (!airborne_) phase_ += hz * dt;
    phase_ -= std::floor(phase_);

    const int beats = kBeats[static_cast<int>(gait_)];
    const int beat = static_cast<int>(phase_ * static_cast<float>(beats));
    if (beat != lastBeat_ && gait_ != Gait::Stand && !airborne_) {
        events.hoofbeats++;
        if (waterDepth_ > 0.05f) events.splashed = true;
    }
    lastBeat_ = beat;
}

}  // namespace ashwa
