#pragma once

#include <cmath>

struct Velocity
{
    float x;
    float y;
    float z;
};

inline float HorizontalSpeed(const Velocity& velocity)
{
    return std::hypot(velocity.x, velocity.z);
}

inline bool UseHorizontalSample(Velocity& current, const Velocity& saved)
{
    if (!std::isfinite(saved.x) || !std::isfinite(saved.z))
        return false;

    current.x = saved.x;
    current.z = saved.z;
    return true;
}

inline bool CarryGlideCommand(Velocity& requested, const Velocity& incoming, const Velocity& command)
{
    const float speed = HorizontalSpeed(command);
    if (!std::isfinite(speed) || speed < 2.0f)
        return false;

    const float incomingError = std::hypot(incoming.x - command.x, incoming.z - command.z);
    const float requestedSpeed = HorizontalSpeed(requested);
    const float requestedAlongCommand = (requested.x * command.x + requested.z * command.z) / speed;
    if (!(incomingError <= 2.0f && requestedSpeed < speed && requestedAlongCommand >= 0.0f))
        return false;

    return UseHorizontalSample(requested, command);
}

inline bool RestoreHorizontal(Velocity& current, const Velocity& saved)
{
    const float savedSpeed = HorizontalSpeed(saved);
    const float currentSpeed = HorizontalSpeed(current);
    if (!std::isfinite(savedSpeed) || !std::isfinite(currentSpeed) ||
        savedSpeed < 2.0f || currentSpeed >= savedSpeed * 0.5f)
    {
        return false;
    }

    return UseHorizontalSample(current, saved);
}
