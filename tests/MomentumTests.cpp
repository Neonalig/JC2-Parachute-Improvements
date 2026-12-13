#include "Momentum.h"

#include <limits>

int main()
{
    const Velocity launch{12.0f, 28.0f, -16.0f};
    Velocity stalled{0.0f, 3.0f, 1.0f};
    if (!RestoreHorizontal(stalled, launch) ||
        stalled.x != launch.x || stalled.z != launch.z || stalled.y != 3.0f)
    {
        return 1;
    }

    Velocity moving{0.0f, 4.0f, 10.0f};
    if (RestoreHorizontal(moving, launch) || moving.z != 10.0f)
        return 2;

    Velocity idle{};
    if (RestoreHorizontal(idle, {1.0f, 28.0f, 0.0f}))
        return 3;

    const float invalid = std::numeric_limits<float>::quiet_NaN();
    if (RestoreHorizontal(idle, {invalid, 0.0f, 16.0f}))
        return 4;

    return 0;
}
