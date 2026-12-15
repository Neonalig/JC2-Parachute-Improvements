#include "Rope.h"
#include "GlideEnergy.h"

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

float GlideClimb(int rate, Velocity velocity)
{
    GlideEnergy energy;
    const float dt = 1.0f / static_cast<float>(rate);
    float height = 0.0f;
    float peak = 0.0f;
    for (int frame = 0; frame < 30 * rate; ++frame)
    {
        Velocity command{velocity.x, 20.0f, velocity.z};
        BalanceGlide(energy, height, velocity, command, dt, false);
        velocity = command;
        height += velocity.y * dt;
        peak = std::max(peak, height);
    }
    return peak;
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

    const float fastClimb = GlideClimb(60, {30.0f, 0.0f, 0.0f});
    if (GlideClimb(60, {4.0f, 0.0f, 0.0f}) != 0.0f ||
        !(fastClimb > 5.0f && fastClimb < 23.0f) ||
        GlideClimb(60, {4.0f, 18.0f, 0.0f}) < 4.0f)
    {
        return 8;
    }

    for (const int rate : rates)
    {
        if (std::abs(GlideClimb(rate, {30.0f, 0.0f, 0.0f}) - fastClimb) > 0.7f)
            return 9;
    }

    GlideEnergy energy;
    Velocity lifted{14.0f, 10.0f, 0.0f};
    BalanceGlide(energy, 50.0f, lifted, lifted, dt, true);
    if (lifted.x != 14.0f || lifted.y != 10.0f || energy.ceiling <= 50.0f)
        return 10;

    Velocity steered{10.0f, -5.0f, 5.0f};
    BalanceGlide(energy, 50.0f, lifted, steered, dt, false);
    if (steered.x != 10.0f || steered.y != -5.0f || steered.z != 5.0f)
        return 11;

    Velocity overshot = lifted;
    BalanceGlide(energy, 1000.0f, lifted, overshot, dt, false);
    if (overshot.y < -1.5f || overshot.y > 0.0f)
        return 12;

    RopeState climb{8.0f};
    if (ReelRope(climb, {9.0f, 6.0f, 0.0f}, {5.0f, 8.0f, 0.0f}, dt, -1.0f).release || !climb.climbing)
        return 13;

    const auto crest = ReelRope(climb, {8.0f, 3.0f, 0.0f}, {5.0f, 0.4f, 0.0f}, dt, -1.0f);
    if (!crest.release || !crest.apex || HorizontalSpeed(crest.acceleration) != 0.0f)
        return 14;

    auto dive = climb;
    const auto forward = ReelRope(dive, {7.0f, -0.1f, 0.0f}, {5.0f, 0.4f, 0.0f}, dt, 1.0f);
    if (forward.release || dive.climbing)
        return 15;

    auto belowLip = climb;
    if (ReelRope(belowLip, {8.0f, 16.0f, 0.0f}, {5.0f, 0.4f, 0.0f}, dt, -1.0f).release)
        return 16;

    if (!WithinPassiveGrappleReleaseRange({0.0f, 6.0f, 0.0f}, {0.0f, -8.0f, 0.0f}) ||
        WithinPassiveGrappleReleaseRange({2.0f, 6.0f, 0.0f}, {}) ||
        WithinPassiveGrappleReleaseRange({3.0f, 3.0f, 0.0f}, {6.0f, 6.0f, 0.0f}) ||
        WithinPassiveGrappleReleaseRange({3.0f, 3.0f, 0.0f}, {invalid, 0.0f, 0.0f}))
    {
        return 17;
    }
}
