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
