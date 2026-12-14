#pragma once

#include "WingsuitFlight.h"

namespace wingsuit
{
constexpr unsigned kDeployAction = 0x7D;
constexpr unsigned kBrakeAction = 0x7E;
constexpr unsigned kBoostAction = 0x7F;
constexpr unsigned kGrappleAction = 0x80;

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

struct Session
{
    const void* owner{};
    const void* context{};
    const void* wire{};
    Flight flight;
    PhysicsObservation physics;
    RopeState rope;
    Controls controls;
    Contact contact;
    Velocity facing;
    Velocity anchor;
    Velocity position;
    Velocity entryVelocity;
    float deployWindow{};
    float groundHold{};
    float launchWindow{};
    bool active{};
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
