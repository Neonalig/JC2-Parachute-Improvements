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

    Velocity partial{9.0f, 4.0f, -12.0f};
    if (!UseHorizontalSample(partial, launch) ||
        partial.x != launch.x || partial.z != launch.z || partial.y != 4.0f)
    {
        return 5;
    }

    if (UseHorizontalSample(partial, {invalid, 0.0f, 0.0f}) || partial.x != launch.x)
        return 6;

    if (!UseHorizontalSample(partial, {}) || partial.x != 0.0f || partial.z != 0.0f || partial.y != 4.0f)
        return 7;

    Velocity waiting{9.0f, -2.0f, -12.0f};
    if (!CarryGlideCommand(waiting, {11.9f, 4.0f, -15.9f}, launch) ||
        waiting.x != launch.x || waiting.z != launch.z || waiting.y != -2.0f)
    {
        return 8;
    }

    Velocity blocked{};
    if (CarryGlideCommand(blocked, {3.0f, 4.0f, -4.0f}, launch) ||
        CarryGlideCommand(blocked, {invalid, 0.0f, 0.0f}, launch))
        return 9;

    Velocity braking{-1.0f, -2.0f, 0.0f};
    if (CarryGlideCommand(braking, launch, launch) || CarryGlideCommand(waiting, launch, launch))
        return 10;

    return 0;
}
