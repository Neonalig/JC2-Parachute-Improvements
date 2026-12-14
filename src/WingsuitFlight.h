#pragma once

#include "Rope.h"

namespace wingsuit
{
constexpr float kGravity = 9.81f;
constexpr float kRadians = 0.0174532925f;
constexpr float kMaxBank = 43.0f * kRadians;

struct Sling
{
    float startDistance{};
    float elapsed{};
    float closest{};
    bool aligned{};
    bool above{};
};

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
    float impactDamage = 1.0f;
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
    float bank{};
    bool empty{};
};

inline Velocity Scale(Velocity v, float s) { return {v.x * s, v.y * s, v.z * s}; }
inline Velocity Add(Velocity a, Velocity b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Velocity Subtract(Velocity a, Velocity b) { return Add(a, Scale(b, -1.0f)); }
inline float Dot(Velocity a, Velocity b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float Speed(Velocity v) { return std::hypot(v.x, v.y, v.z); }

inline Velocity ChuteEntry(Velocity velocity, Velocity facing)
{
    const float speed = HorizontalSpeed(velocity);
    return {facing.x * speed, velocity.y, facing.z * speed};
}

// A reel has one stroke. Pass the anchor with the acquired velocity even on a wide miss.
inline RopeStep ReelSling(Sling& sling, Velocity offset, Velocity velocity, float dt, float pitchInput = 0.0f, float steer = 0.0f)
{
    constexpr float reelSpeed = 36.0f;
    const float distance = Speed(offset);
    if (!std::isfinite(distance) || distance <= 3.0f)
        return {{}, true, true};

    const auto axis = Scale(offset, 1.0f / distance);
    const float inward = Dot(axis, velocity);
    if (sling.startDistance == 0.0f)
    {
        sling.startDistance = distance;
        sling.closest = distance;
        sling.above = offset.y > 0.0f;
    }
    sling.elapsed += dt;
    sling.closest = std::min(sling.closest, distance);
    const float horizontal = HorizontalSpeed(velocity);
    const float along = axis.x * velocity.x + axis.z * velocity.z;
    const bool passed = sling.aligned && along <= 0.0f && HorizontalSpeed(axis) > 0.1f;
    sling.aligned = sling.aligned || along > 2.0f;
    const bool approached = sling.closest < sling.startDistance * 0.75f;
    const bool crest = sling.above && pitchInput > 0.18f && velocity.y > 0.0f &&
                       offset.y <= 0.0f && HorizontalSpeed(offset) <= 12.0f;
    const bool movingAway = inward < 0.0f && distance > sling.closest + 0.25f;
    const bool spent = sling.elapsed >= sling.startDistance / reelSpeed + 0.35f;
    if (spent || (approached && (movingAway || passed || crest)))
        return {{}, true, true};

    // Reduce sideways drift while drawing in. Leave room to steer past the attachment.
    const auto lateral = Subtract(velocity, Scale(axis, inward));
    const float pull = std::clamp((reelSpeed - inward) * 3.0f, 0.0f, 52.0f);
    const float steering = std::clamp(steer, -1.0f, 1.0f);
    const float damping = 1.2f - 0.7f * std::abs(steering);
    auto acceleration = Subtract(Scale(axis, pull), Scale(lateral, damping));
    // Steer across the line as tension builds, carrying the turn through release.
    const float side = steering * std::min(12.0f, horizontal) / std::max(1.0f, horizontal);
    acceleration.x -= side * velocity.z;
    acceleration.z += side * velocity.x;
    const float alignment = std::clamp(along / std::max(horizontal, 1.0f), 0.0f, 1.0f);
    const float forward = alignment * std::clamp(reelSpeed + 8.0f - horizontal, 0.0f, 10.0f);
    acceleration.x += forward * velocity.x / std::max(horizontal, 1.0f);
    acceleration.z += forward * velocity.z / std::max(horizontal, 1.0f);
    const float lift = std::clamp(1.0f - HorizontalSpeed(offset) / 30.0f, 0.0f, 1.0f);
    acceleration.y += alignment * kGravity * lift * std::clamp(1.0f + pitchInput, 0.0f, 2.0f);
    return {Scale(acceleration, std::min(1.0f, 64.0f / std::max(1.0f, Speed(acceleration)))), false, true};
}

inline Velocity BeginGlide(Velocity incoming, Velocity facing)
{
    const float speed = Speed(incoming);
    if (!std::isfinite(speed) || speed < 0.1f)
        return {};
    const float horizontal = HorizontalSpeed(incoming);
    if (incoming.y > 0.0f)
        return {incoming.x, std::min(incoming.y, horizontal * 0.14f), incoming.z};
    const auto direction = horizontal > 0.7f ? Scale(incoming, 1.0f / horizontal) : facing;
    const float fall = -incoming.y;
    const float forward = horizontal + std::clamp(fall * 0.18f - horizontal, 0.0f, 7.0f);
    const float sink = std::min(fall, std::clamp(2.0f + forward * 0.22f, 3.0f, 9.0f));
    return {direction.x * forward, -sink, direction.z * forward};
}

inline bool BrakedOut(const Tuning& tuning, const Booster& booster, const Flight& flight,
                      Controls controls, Velocity velocity, bool supported)
{
    const bool thrust = booster.enabled && controls.boost && !flight.empty;
    const float exitSpeed = tuning.stallSpeed * (supported ? 0.55f : 0.4f);
    return controls.brake && !thrust && Speed(velocity) < exitSpeed;
}

inline float Approach(float value, float target, float delta)
{
    return value + std::clamp(target - value, -delta, delta);
}

inline float SteeringAuthority(float speed, float stallSpeed, float flare)
{
    const float start = stallSpeed * (0.35f + 0.50f * flare);
    const float full = stallSpeed * (1.0f + 0.20f * flare);
    return std::clamp((speed - start) / (full - start), 0.0f, 1.0f);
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
    const float flare = std::clamp(controls.pitch, 0.0f, 1.0f);
    const float steering = SteeringAuthority(horizontal, tuning.stallSpeed, flare);
    const float sidePull = (incoming.x * ropeAcceleration.z - incoming.z * ropeAcceleration.x) /
                           std::max(horizontal, 1.0f);
    const float bankInput = std::clamp(controls.yaw + sidePull / 52.0f, -1.0f, 1.0f);
    const float bankTarget = bankInput * kMaxBank * steering;
    const float bankStep = (bankTarget - flight.bank) * (1.0f - std::exp(-8.0f * dt));
    flight.bank = Approach(flight.bank, flight.bank + bankStep, 110.0f * kRadians * dt);
    const float turnLimit = tuning.turnRate * kRadians;
    const float lateralLift = 1.35f * kGravity * std::tan(flight.bank) * steering;
    const float bankTurn = std::clamp(lateralLift / std::max(1.0f, horizontal), -turnLimit, turnLimit);
    const float track = horizontal > 0.7f ? std::atan2(incoming.x, incoming.z) : std::atan2(facing.x, facing.z);
    // JC2 looks down local -Z. Positive yaw turns toward the left wing.
    const float yaw = track - bankTurn * dt;
    const float glide = std::atan(1.0f / tuning.glideRatio);
    const float dive = tuning.maxDive * kRadians;
    const float climbReserve = std::clamp((horizontal - tuning.stallSpeed) / (tuning.stallSpeed * 1.15f), 0.0f, 1.0f);
    const float climb = tuning.maxClimb * kRadians * climbReserve;
    // Let a downward reel build speed before a flare lifts the nose over the anchor.
    const float reelDive = std::clamp(-ropeAcceleration.y / 24.0f, 0.0f, 1.0f);
    const float input = std::clamp(controls.pitch - flare * reelDive, -1.0f, 1.0f);
    float target = -glide + input * (input >= 0.0f ? climb + glide : dive - glide);
    const float stallPitch = -std::min(dive, std::max(glide, 18.0f * kRadians));
    target = stallPitch + (target - stallPitch) * authority;
    if (thrust > 0.0f && controls.brake)
        target = 70.0f * kRadians;
    else if (controls.brake)
        target = std::min(0.0f, target + 0.16f);
    const float pitch = Approach(speed > 0.7f ? std::atan2(incoming.y, horizontal) : -glide,
                                 target, tuning.pitchRate * kRadians * dt);

    // Gravity returns speed in a dive and takes speed in a climb. Drag grows with airspeed.
    const float drag = kGravity * std::sin(glide) * std::pow(speed / (0.48f * tuning.maxSpeed), 2.0f);
    const float inducedDrag = std::abs(lateralLift) * 0.17f + flare * speed * 0.07f;
    const float brake = controls.brake && thrust == 0.0f ? speed * tuning.airBrake : 0.0f;
    speed = std::max(0.0f, speed + (thrust - kGravity * std::sin(pitch) - drag - inducedDrag - brake) * dt);
    const float plane = speed * std::cos(pitch);
    const float climbLimit = horizontal * std::tan(climb);
    const float vertical = thrust > 0.0f ? speed * std::sin(pitch) :
                           std::min(speed * std::sin(pitch), std::max(climbLimit, incoming.y - kGravity * dt));
    const Velocity velocity{plane * std::sin(yaw), vertical, plane * std::cos(yaw)};
    const auto pulled = Add(velocity, Scale(ropeAcceleration, dt));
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

    const bool hard = inward > 7.0f && inward > 0.45f * Speed(velocity);
    velocity = Add(velocity, Scale(normal, inward - (hard ? 0.0f : allowable)));
    if (hard)
        velocity = Scale(velocity, 0.55f);
    return hard;
}

inline float ObservedImpactSpeed(Velocity previous, Velocity measured, Contact contact, float dt)
{
    const float normalLength = Speed(contact.normal);
    if (!contact.hit || !(normalLength > 0.8f && normalLength < 1.2f) || !std::isfinite(contact.clearance) ||
        !(dt > 0.0f) || !std::isfinite(Speed(measured)) || !std::isfinite(Speed(previous)))
        return 0.0f;

    const auto normal = Scale(contact.normal, 1.0f / normalLength);
    const float expectedInward = -Dot(previous, normal);
    const float measuredInward = -Dot(measured, normal);
    if (expectedInward <= 1.5f || measuredInward >= expectedInward * 0.5f ||
        contact.clearance > std::max(0.30f, 2.0f * dt * expectedInward))
        return 0.0f;
    return expectedInward;
}

inline float ImpactHealth(float current, float before, float maximum, float inward, float scale)
{
    if (!(inward > 4.0f && maximum > 0.0f && before > 0.0f && current > 0.0f && scale > 0.0f))
        return current;
    // Credit damage already dealt by JC2. Leave lethal hits to native damage handling.
    const float loss = maximum * (inward - 4.0f) * 0.025f * scale;
    return std::min(current, std::max(maximum * 0.01f, before - loss));
}

}
