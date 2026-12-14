#pragma once

#include "Rope.h"

namespace wingsuit
{
constexpr float kGravity = 9.81f;
constexpr float kRadians = 0.0174532925f;

struct Tuning
{
    float glideRatio = 3.4f;
    float stallSpeed = 15.0f;
    float maxSpeed = 82.0f;
    float turnRate = 100.0f;
    float pitchRate = 75.0f;
    float maxDive = 70.0f;
    float maxClimb = 30.0f;
    float airBrake = 2.4f;
};

struct Booster
{
    bool enabled = false;
    float acceleration = 25.0f;
    float maxSpeed = 100.0f;
    float duration = 4.0f;
    float recharge = 8.0f;
};

struct Controls
{
    float pitch{};
    float yaw{};
    bool brake{};
    bool boost{};
};

struct Flight
{
    float charge = 1.0f;
    bool empty{};
};

inline Velocity Scale(Velocity v, float s) { return {v.x * s, v.y * s, v.z * s}; }
inline Velocity Add(Velocity a, Velocity b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Velocity Subtract(Velocity a, Velocity b) { return Add(a, Scale(b, -1.0f)); }
inline float Dot(Velocity a, Velocity b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float Speed(Velocity v) { return std::hypot(v.x, v.y, v.z); }

inline float Approach(float value, float target, float delta)
{
    return value + std::clamp(target - value, -delta, delta);
}

inline Velocity StepFlight(Flight& flight, const Tuning& tuning, const Booster& booster, Controls controls,
                           Velocity incoming, Velocity facing, Velocity ropeAcceleration, float dt)
{
    if (!(dt > 0.0f && dt <= 0.125f) || !std::isfinite(Speed(incoming)))
        return incoming;

    float thrust = 0.0f;
    if (booster.enabled && controls.boost && !flight.empty)
    {
        const float fraction = std::min(1.0f, flight.charge * booster.duration / dt);
        flight.charge = std::max(0.0f, flight.charge - dt / booster.duration);
        flight.empty = flight.charge == 0.0f;
        thrust = booster.acceleration * fraction;
    }
    else if (booster.enabled && !controls.boost)
    {
        flight.charge = std::min(1.0f, flight.charge + dt / booster.recharge);
        if (flight.charge >= 0.2f)
            flight.empty = false;
    }

    const float horizontal = HorizontalSpeed(incoming);
    float speed = Speed(incoming);
    const float authority = std::clamp(std::max(speed, thrust) / tuning.stallSpeed, 0.0f, 1.0f);
    const float yaw = (horizontal > 0.7f ? std::atan2(incoming.x, incoming.z) : std::atan2(facing.x, facing.z)) +
                      controls.yaw * tuning.turnRate * kRadians * authority * dt * (controls.brake ? 1.6f : 1.0f);
    const float glide = std::atan(1.0f / tuning.glideRatio);
    const float dive = tuning.maxDive * kRadians;
    const float climb = tuning.maxClimb * kRadians;
    const float input = std::clamp(controls.pitch, -1.0f, 1.0f);
    float target = -glide + input * (input >= 0.0f ? climb + glide : dive - glide);
    target = -dive + (target + dive) * authority;
    if (thrust > 0.0f && controls.brake)
        target = 70.0f * kRadians;
    else if (controls.brake)
        target = std::min(0.0f, target + 0.16f);
    const float pitch = Approach(speed > 0.7f ? std::atan2(incoming.y, horizontal) : -glide,
                                 target, tuning.pitchRate * kRadians * dt);

    // Gravity returns speed in a dive and takes speed in a climb. Drag grows with airspeed.
    const float drag = kGravity * std::sin(glide) * std::pow(speed / (0.67f * tuning.maxSpeed), 2.0f);
    const float brake = controls.brake && thrust == 0.0f ? speed * tuning.airBrake : 0.0f;
    speed = std::max(0.0f, speed + (thrust - kGravity * std::sin(pitch) - drag - brake) * dt);
    const float plane = speed * std::cos(pitch);
    const Velocity velocity{plane * std::sin(yaw), speed * std::sin(pitch), plane * std::cos(yaw)};
    const Velocity pulled = Add(velocity, Scale(ropeAcceleration, dt));
    const float cap = booster.enabled ? std::max(tuning.maxSpeed, booster.maxSpeed) : tuning.maxSpeed;
    const float pulledSpeed = Speed(pulled);
    return pulledSpeed > cap ? Scale(pulled, cap / pulledSpeed) : pulled;
}

struct Contact
{
    Velocity normal{};
    float clearance{};
    bool hit{};
};

inline bool ResolveContact(Velocity& velocity, Contact contact, float dt)
{
    const float length = Speed(contact.normal);
    if (!contact.hit || !(length > 0.8f && length < 1.2f) || !std::isfinite(contact.clearance) || !(dt > 0.0f))
        return false;

    const Velocity normal = Scale(contact.normal, 1.0f / length);
    const float inward = -Dot(velocity, normal);
    const float allowable = std::max(0.0f, contact.clearance) / dt;
    if (inward <= allowable)
        return false;

    const bool hard = inward > 7.0f && (normal.y > 0.5f || inward > 0.55f * Speed(velocity));
    velocity = Add(velocity, Scale(normal, inward - (hard ? 0.0f : allowable)));
    if (hard)
        velocity = Scale(velocity, 0.55f);
    return hard;
}
}
