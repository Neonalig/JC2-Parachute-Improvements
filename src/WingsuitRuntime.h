#pragma once

#include "WingsuitFlight.h"

namespace wingsuit
{
constexpr unsigned kDeployAction = 0x7D;
constexpr unsigned kBrakeAction = 0x7E;
constexpr unsigned kBoostAction = 0x7F;
constexpr unsigned kGrappleAction = 0x80;

struct Session
{
    const void* owner{};
    const void* context{};
    const void* wire{};
    Flight flight;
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
