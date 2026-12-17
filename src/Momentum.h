#pragma once

#include "Velocity.h"

inline void AirBrake(Velocity& velocity, float timestep, float speedLimit)
{
    if (!(timestep > 0.0f && timestep <= 0.25f))
        return;
    const float speed = HorizontalSpeed(velocity);
    if (!(speed > 0.0f && std::isfinite(speed)))
        return;
    const float retain = std::fmin(speed, speedLimit) / speed * std::exp(-2.4f * timestep);
    velocity.x *= retain;
    velocity.z *= retain;
}

inline void AirBrake(Velocity& velocity, float timestep)
{
    AirBrake(velocity, timestep, HorizontalSpeed(velocity));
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
