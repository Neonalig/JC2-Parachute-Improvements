#pragma once

#include "Momentum.h"

#include <algorithm>

struct RopeState
{
    float length{};
    bool approached{};
};

struct RopeStep
{
    Velocity acceleration{};
    bool release{};
    bool valid{};
};

inline RopeStep ReelRope(RopeState& rope, const Velocity& toAnchor, const Velocity& velocity, float dt)
{
    constexpr float reelSpeed = 24.0f;
    constexpr float clearance = 3.0f;
    constexpr float spring = 16.0f;
    constexpr float damping = 4.0f;
    constexpr float maxAcceleration = 45.0f;

    const float distance = std::hypot(toAnchor.x, toAnchor.y, toAnchor.z);
    if (!std::isfinite(distance) || !(dt >= 0.0f && dt <= 0.25f))
        return {};

    if (distance <= clearance)
        return {{}, true, true};

    const Velocity axis{toAnchor.x / distance, toAnchor.y / distance, toAnchor.z / distance};
    const float inward = axis.x * velocity.x + axis.y * velocity.y + axis.z * velocity.z;
    if (!std::isfinite(inward))
        return {};

    // Unhook after swinging past the anchor or clearing its height near the lip.
    if (rope.approached && (inward < -0.5f || (toAnchor.y <= 0.0f && velocity.y > 0.0f)))
        return {{}, true, true};
    if (distance <= 8.0f && inward > 1.0f)
        rope.approached = true;

    if (rope.length == 0.0f)
        rope.length = distance;
    const float nextLength = std::max(clearance, rope.length - reelSpeed * dt);
    const float stretch = distance - (rope.length + nextLength) * 0.5f;
    rope.length = nextLength;
    if (stretch <= 0.0f)
        return {{}, false, true};

    const float tension = std::clamp(spring * stretch - damping * inward, 0.0f, maxAcceleration);
    return {{axis.x * tension, axis.y * tension, axis.z * tension}, false, true};
}
