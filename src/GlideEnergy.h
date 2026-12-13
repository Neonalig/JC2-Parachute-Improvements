#pragma once

#include "Momentum.h"

#include <algorithm>

struct GlideEnergy
{
    float ceiling{};
    bool seeded{};
};

inline void BalanceGlide(GlideEnergy& energy, float height, const Velocity& incoming,
                         Velocity& command, float dt, bool underPull)
{
    constexpr float gravity = 18.0f;
    constexpr float stallSpeed = 9.0f;
    constexpr float coastDrag = 5.0f;
    const float speed = HorizontalSpeed(incoming);
    if (!std::isfinite(height) || !std::isfinite(speed) || !std::isfinite(incoming.y) ||
        !std::isfinite(command.y) || !(dt > 0.0f && dt <= 0.25f))
    {
        return;
    }

    const float reserve = std::max(0.0f, speed * speed - stallSpeed * stallSpeed);
    const float rising = std::max(0.0f, incoming.y);
    if (!energy.seeded || underPull)
    {
        energy = {height + (reserve + rising * rising) / (2.0f * gravity), true};
        if (underPull)
            return;
    }

    if (command.y <= 0.0f)
        return;

    const float headroom = energy.ceiling - height;
    const float coast = std::max(0.0f, rising - coastDrag * dt);
    const float lift = reserve / (2.0f * stallSpeed * stallSpeed) * gravity;
    const float stallSink = coast == 0.0f ? std::clamp((stallSpeed + 2.0f - speed) * 0.5f, 0.0f, 1.0f) * 1.5f : 0.0f;
    const float ceilingSpeed = std::max(-1.5f, headroom * 2.0f);
    const float allowed = std::min(coast + lift * dt - stallSink, ceilingSpeed);
    command.y = std::min(command.y, allowed);

    // Pay for additional lift with forward speed. Native steering still chooses the direction.
    const float commandSpeed = HorizontalSpeed(command);
    if (command.y > 0.0f && commandSpeed > stallSpeed)
    {
        const float heightAfterStep = headroom - command.y * dt;
        const float remaining = 2.0f * gravity * heightAfterStep - command.y * command.y;
        const float allowedSpeed = std::sqrt(stallSpeed * stallSpeed + std::max(0.0f, remaining));
        const float scale = std::min(1.0f, allowedSpeed / commandSpeed);
        command.x *= scale;
        command.z *= scale;
    }
}
