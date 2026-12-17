#include "Momentum.h"

#include <initializer_list>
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

    Velocity waiting{5.0f, -2.0f, 3.0f};
    if (!KeepIncomingGlide(waiting, {8.0f, 4.0f, 0.0f}) ||
        waiting.x != 8.0f || waiting.z != 3.0f || waiting.y != -2.0f)
    {
        return 8;
    }

    Velocity blocked{};
    if (KeepIncomingGlide(blocked, {}) || KeepIncomingGlide(blocked, {invalid, 0.0f, 0.0f}))
        return 9;

    Velocity braking{-1.0f, -2.0f, 0.0f};
    const Velocity forward{1.0f, 0.0f, 0.0f};
    if (KeepIncomingGlide(braking, forward) || KeepIncomingGlide(waiting, forward))
        return 10;

    // Between native glide updates, the result must be independent of the number of physics steps.
    for (const int rate : {30, 60, 120, 144, 240})
    {
        Velocity glide{24.0f, -4.0f, -18.0f};
        Velocity regenerated = glide;
        float speedLimit = HorizontalSpeed(glide);
        for (int frame = 0; frame < rate; ++frame)
        {
            AirBrake(glide, 1.0f / static_cast<float>(rate));
            regenerated = {24.0f, -4.0f, -18.0f};
            AirBrake(regenerated, 1.0f / static_cast<float>(rate), speedLimit);
            speedLimit = HorizontalSpeed(regenerated);
        }
        if (std::abs(HorizontalSpeed(glide) - 30.0f * std::exp(-2.4f)) > 0.001f ||
            std::abs(HorizontalSpeed(glide) - speedLimit) > 0.001f ||
            regenerated.y != -4.0f || std::abs(glide.x * 3.0f + glide.z * 4.0f) > 0.001f)
            return 12;
        Velocity current{28.0f, 4.0f, 0.0f};
        for (int frame = 0; frame < rate; ++frame)
        {
            if (frame == rate / 2)
                current.x = 8.0f;

            Velocity requested{current.x - 1.0f / static_cast<float>(rate), -3.0f, 0.0f};
            if (!KeepIncomingGlide(requested, current) || requested.x != current.x || requested.y != -3.0f)
                return 11;
            current = requested;
        }
    }

    return 0;
}
