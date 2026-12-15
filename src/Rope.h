#pragma once

#include "Velocity.h"

#include <algorithm>

struct RopeState
{
    float length{};
    bool approached{};
    bool climbing{};
};

struct RopeStep
{
    Velocity acceleration{};
    bool release{};
    bool valid{};
    bool apex{};
};

struct RopeTuning
{
    float reelSpeed = 24.0f;
    float damping = 4.0f;
    float assist = 0.0f;
    float maxAcceleration = 45.0f;
};

inline bool WithinPassiveGrappleReleaseRange(const Velocity& toAnchor, const Velocity& velocity)
{
    constexpr float maxDistance = 6.0f;
    constexpr float maxSpeed = 8.0f;
    return std::hypot(toAnchor.x, toAnchor.y, toAnchor.z) <= maxDistance &&
           std::hypot(velocity.x, velocity.y, velocity.z) <= maxSpeed;
}

inline RopeStep ReelRope(RopeState& rope, const Velocity& toAnchor, const Velocity& velocity, float dt,
                         float pitch = 0.0f, RopeTuning tuning = {})
{
    constexpr float clearance = 3.0f;
    constexpr float spring = 16.0f;

    const float distance = std::hypot(toAnchor.x, toAnchor.y, toAnchor.z);
    if (!std::isfinite(distance) || !std::isfinite(pitch) || !(dt >= 0.0f && dt <= 0.25f))
        return {};

    if (distance <= clearance)
        return {{}, true, true};

    const Velocity axis{toAnchor.x / distance, toAnchor.y / distance, toAnchor.z / distance};
    const float inward = axis.x * velocity.x + axis.y * velocity.y + axis.z * velocity.z;
    if (!std::isfinite(inward))
        return {};

    const bool diving = pitch > 0.18f;
    if (diving)
        rope.climbing = false;
    else if (pitch < -0.18f && velocity.y > 2.0f)
        rope.climbing = true;

    // Pull-up releases near the crest, even on a swing that stays outside the contact radius.
    const bool nearLip = HorizontalSpeed(toAnchor) <= 12.0f && toAnchor.y <= 8.0f;
    if (rope.climbing && nearLip && (toAnchor.y <= 0.8f || velocity.y <= 0.6f))
        return {{}, true, true, true};

    if (rope.approached && (inward < -0.5f || (!diving && toAnchor.y <= 0.0f && velocity.y > 0.0f)))
        return {{}, true, true};
    if (distance <= 8.0f && inward > 1.0f)
        rope.approached = true;

    if (rope.length == 0.0f)
        rope.length = distance;
    const float approach = rope.climbing && nearLip ? std::clamp(toAnchor.y / 8.0f, 0.0f, 1.0f) : 1.0f;
    const float nextLength = std::max(clearance, rope.length - tuning.reelSpeed * approach * dt);
    const float stretch = distance - (rope.length + nextLength) * 0.5f;
    rope.length = nextLength;
    if (stretch <= 0.0f)
        return {{}, false, true};

    const float assist = tuning.assist * std::clamp(1.0f - inward / tuning.reelSpeed, 0.0f, 1.0f) * approach;
    const float tension = std::clamp(spring * stretch - tuning.damping * inward + assist,
                                     0.0f, tuning.maxAcceleration * approach);
    return {{axis.x * tension, axis.y * tension, axis.z * tension}, false, true};
}
