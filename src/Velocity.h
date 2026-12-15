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
