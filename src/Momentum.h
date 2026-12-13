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

inline bool KeepIncomingGlide(Velocity& requested, const Velocity& incoming)
{
    const float speed = HorizontalSpeed(incoming);
    if (!std::isfinite(speed) || speed == 0.0f)
        return false;

    const float alongX = incoming.x / speed;
    const float alongZ = incoming.z / speed;
    const float projected = requested.x * alongX + requested.z * alongZ;
    if (!(projected >= 0.0f && projected < speed))
        return false;

    const float missing = speed - projected;
    requested.x += alongX * missing;
    requested.z += alongZ * missing;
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
