#pragma once

#include "WingsuitFlight.h"

#include <cstdint>

namespace wingsuit
{
constexpr unsigned kDeployAction = 0x7D;
constexpr unsigned kBrakeAction = 0x7E;
constexpr unsigned kBoostAction = 0x7F;
constexpr unsigned kGrappleAction = 0x80;
constexpr unsigned kFlyingState = 4;

inline bool IsFlightPhysics(unsigned state)
{
    return state == 1 || state == 2 || state == kFlyingState;
}

inline bool CanGlide(bool controlledAir, unsigned state)
{
    return controlledAir && IsFlightPhysics(state);
}

struct PhysicsObservation
{
    unsigned state{};
    unsigned steps{};
    unsigned thread{};

    void Observe(unsigned nativeState, unsigned currentThread)
    {
        if (thread != currentThread)
        {
            thread = currentThread;
            steps = 0;
        }
        state = nativeState;
        if (steps < 2)
            ++steps;
    }

    bool Ready() const { return steps == 2; }
};

// CCameraMovementFreefall accumulates the two frame deltas in this order.
struct LookAngles
{
    float yaw;
    float pitch;
};

struct CameraAxes
{
    LookAngles look;
    float minYaw;
    float maxYaw;
    float minPitch;
    float maxPitch;

    void FreeYaw()
    {
        // JC2 only clamps an axis when the upper endpoint exceeds the lower.
        minYaw = maxYaw = 0.0f;
    }
};

static_assert(sizeof(CameraAxes) == 6 * sizeof(float));

struct Orbit
{
    std::uint64_t updated{};
    float heading{};
    float height{};
    LookAngles look{};
};

struct Session
{
    Orbit orbit;
    const void* owner{};
    const void* context{};
    const void* wire{};
    Flight flight;
    PhysicsObservation physics;
    Sling rope;
    Controls controls;
    Contact contact;
    Velocity facing;
    Velocity anchor;
    Velocity position;
    Velocity entryVelocity{};
    Velocity glideVelocity{};
    float deployWindow{};
    float redeployDelay{};
    float glideElapsed{};
    float healthSample{};
    float pendingImpactSpeed{};
    float impactCooldown{};
    std::uint64_t nextFlightTrace{};
    float groundHold{};
    float launchWindow{};
    bool active{};
    bool controlledAir{};
    bool commandReady{};
    bool reportedReady{};
    bool suspended{};
    bool releaseRope{};
    bool impact{};
    bool launched{};
    bool launchHeld{};
    bool deployHeld{};
    bool brakeHeld{};
    bool carry{};
};
}
