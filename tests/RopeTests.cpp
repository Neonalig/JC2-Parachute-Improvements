#include "Rope.h"

#include <limits>

struct Swing
{
    Velocity velocity;
    float seconds;
};

Swing SimulateSwing(int rate)
{
    RopeState rope;
    Velocity anchor{25.0f, 14.0f, 0.0f};
    Velocity velocity{3.0f, 0.0f, 8.0f};
    const float dt = 1.0f / static_cast<float>(rate);
    for (int frame = 0; frame < 5 * rate; ++frame)
    {
        const auto step = ReelRope(rope, anchor, velocity, dt);
        if (step.release)
            return {velocity, static_cast<float>(frame) * dt};
        velocity.x += step.acceleration.x * dt;
        velocity.y += (step.acceleration.y - 7.0f) * dt;
        velocity.z += step.acceleration.z * dt;
        anchor.x -= velocity.x * dt;
        anchor.y -= velocity.y * dt;
        anchor.z -= velocity.z * dt;
    }
    return {};
}

int main()
{
    constexpr float dt = 1.0f / 60.0f;
    RopeState slack{20.0f};
    const auto loose = ReelRope(slack, {12.0f, 0.0f, 0.0f}, {-10.0f, 0.0f, 0.0f}, dt);
    if (!loose.valid || loose.release || loose.acceleration.x != 0.0f || slack.length >= 20.0f)
        return 1;

    RopeState taut{12.0f};
    const auto pull = ReelRope(taut, {12.0f, 9.0f, 0.0f}, {0.0f, 0.0f, 18.0f}, dt);
    const auto magnitude = std::hypot(pull.acceleration.x, pull.acceleration.y);
    if (!pull.valid || pull.release || pull.acceleration.x <= 0.0f || pull.acceleration.y <= 0.0f ||
        pull.acceleration.z != 0.0f || magnitude > 45.01f)
    {
        return 2;
    }

    RopeState apex{6.0f};
    if (ReelRope(apex, {5.0f, 0.3f, 1.0f}, {3.0f, 8.0f, 0.0f}, dt).release ||
        !ReelRope(apex, {4.9f, -0.1f, 1.0f}, {3.0f, 8.0f, 0.0f}, dt).release)
    {
        return 3;
    }

    RopeState passed{4.0f, true};
    const auto release = ReelRope(passed, {-4.0f, 4.0f, 3.0f}, {8.0f, 1.0f, 0.0f}, dt);
    if (!release.release || HorizontalSpeed(release.acceleration) != 0.0f)
        return 4;

    const auto invalid = std::numeric_limits<float>::quiet_NaN();
    if (ReelRope(passed, {invalid, 1.0f, 2.0f}, {}, dt).valid ||
        ReelRope(passed, {4.0f, 0.0f, 0.0f}, {}, -dt).valid)
    {
        return 5;
    }

    const auto baseline = SimulateSwing(60);
    if (!(baseline.seconds > 0.0f && baseline.velocity.y > 4.0f))
        return 6;
    constexpr int rates[]{30, 120, 144, 240};
    for (const int rate : rates)
    {
        const auto swing = SimulateSwing(rate);
        if (std::abs(swing.seconds - baseline.seconds) > 0.08f ||
            std::abs(swing.velocity.x - baseline.velocity.x) > 1.5f ||
            std::abs(swing.velocity.y - baseline.velocity.y) > 1.5f ||
            std::abs(swing.velocity.z - baseline.velocity.z) > 1.5f)
        {
            return 7;
        }
    }
}
