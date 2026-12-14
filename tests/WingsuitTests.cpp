#include "WingsuitRuntime.h"

#include <cstdio>
#include <cstring>

namespace
{
using namespace wingsuit;

Velocity Fly(Controls controls, float seconds, int rate)
{
    Flight flight;
    Velocity velocity{0.0f, -10.0f, 38.0f};
    const float dt = 1.0f / static_cast<float>(rate);
    for (int step = 0; step < static_cast<int>(seconds * static_cast<float>(rate)); ++step)
        velocity = StepFlight(flight, {}, {}, controls, velocity, {0.0f, 0.0f, 1.0f}, {}, dt);
    return velocity;
}

bool Check(bool condition, const char* description)
{
    if (!condition)
        std::fprintf(stderr, "%s\n", description);
    return condition;
}
}

int main()
{
    constexpr float dt = 1.0f / 60.0f;
    const auto dive = Fly({-1.0f, 0.0f, false, false}, 2.0f, 60);
    const auto climb = Fly({1.0f, 0.0f, false, false}, 2.0f, 60);
    const auto glide = Fly({}, 2.0f, 60);
    const auto turn = Fly({0.0f, 0.6f, false, false}, 0.5f, 60);
    const auto brake = Fly({0.0f, 0.6f, true, false}, 0.5f, 60);
    bool passed = Check(dive.y < glide.y && Speed(dive) > Speed(glide), "Diving should trade altitude for speed.");
    passed &= Check(climb.y > 0.0f && Speed(climb) < Speed(glide), "A flare should trade speed for altitude.");
    passed &= Check(turn.x < 0.0f && std::atan2(brake.x, brake.z) < std::atan2(turn.x, turn.z) &&
                    Speed(brake) < Speed(turn), "Air braking should slow flight and tighten turns.");
    passed &= Check(Speed(Subtract(dive, Fly({-1.0f, 0.0f, false, false}, 2.0f, 144))) < 0.4f,
                    "Pitch and speed should remain consistent across simulation step sizes.");

    constexpr Velocity facing{0.0f, 0.0f, 1.0f};
    const auto fromChute = BeginGlide({0.0f, -5.0f, 24.0f}, facing);
    const auto fromFall = BeginGlide({0.0f, -24.0f, 0.0f}, facing);
    passed &= Check(std::abs(fromChute.z - 24.0f) < 0.01f, "A shallow chute transfer should carry its forward speed.");
    passed &= Check(fromFall.z > 3.0f && fromFall.z < 7.0f && fromFall.y >= -4.0f,
                    "Deploying in a steep fall should start forward with a shallow sink.");
    Flight gentleEntry;
    auto entryVelocity = BeginGlide({0.0f, -65.0f, 0.0f}, facing);
    for (int step = 0; step < 120; ++step)
        entryVelocity = StepFlight(gentleEntry, {}, {}, {}, entryVelocity, facing, {}, dt);
    passed &= Check(entryVelocity.z < 14.0f && entryVelocity.y > -5.0f,
                    "A steep freefall should settle into a gentle neutral glide.");
    passed &= Check(Speed(BeginGlide({}, facing)) == 0.0f, "Deploying at rest should not grant free speed.");

    Flight stall;
    Flight fast;
    const auto slowTurn = StepFlight(stall, {}, {}, {0.0f, 1.0f}, {0.0f, 0.0f, 6.0f}, facing, {}, dt);
    const auto fastTurn = StepFlight(fast, {}, {}, {0.0f, 1.0f}, {0.0f, 0.0f, 24.0f}, facing, {}, dt);
    passed &= Check(slowTurn.y < 0.0f && std::abs(slowTurn.x) < std::abs(fastTurn.x) * 0.3f,
                    "Low airspeed should reduce steering and lower the nose to recover speed.");

    Flight stationary;
    const auto stalledTurn = StepFlight(stationary, {}, {}, {0.0f, 1.0f}, {}, facing, {}, dt);
    passed &= Check(stationary.bank == 0.0f && stalledTurn.x == 0.0f,
                    "Steering at rest must not rotate or bank the suit.");
    const auto fromUpdraft = BeginGlide({0.0f, 30.0f, 8.0f}, facing);
    passed &= Check(fromUpdraft.z == 8.0f && fromUpdraft.y < 1.2f,
                    "Deploying from a rising chute must not turn its lift into wingsuit thrust.");
    Flight slowClimb;
    auto climbing = Velocity{0.0f, 0.0f, 8.0f};
    for (int frame = 0; frame < 30; ++frame)
        climbing = StepFlight(slowClimb, {}, {}, {1.0f, 0.0f}, climbing, facing, {}, dt);
    passed &= Check(climbing.y <= 0.0f, "A slow unpowered glide must not climb on pitch input alone.");

    RopeState chuteLine;
    Sling flightLine;
    const Velocity elevatedAnchor{0.0f, 14.0f, 23.0f};
    const Velocity approach{0.0f, -3.0f, 18.0f};
    const auto chutePull = ReelRope(chuteLine, elevatedAnchor, approach, dt);
    const auto wingPull = ReelSling(flightLine, elevatedAnchor, approach, dt);
    passed &= Check(wingPull.valid && wingPull.acceleration.z > chutePull.acceleration.z + 8.0f &&
                    wingPull.acceleration.y > 3.0f,
                    "A newly taut wingsuit grapple should pull forward and upward at glide speed.");

    const auto transfer = ChuteEntry({0.0f, -5.0f, 22.0f}, {1.0f, 0.0f, 0.0f});
    passed &= Check(transfer.x == 22.0f && transfer.z == 0.0f && transfer.y == -5.0f,
                    "A chute cut should use the heading at deployment even while drifting sideways.");

    for (const int rate : {30, 60, 160})
    {
        const float step = 1.0f / static_cast<float>(rate);
        float previousHeading = 180.0f;
        for (const float steer : {-1.0f, 0.0f, 1.0f})
        {
            Sling line;
            Flight flight;
            Velocity offset{44.23f, -36.30f, 37.70f};
            Velocity travel{1.1f, 0.12f, 15.22f};
            bool released = false;
            for (int frame = 0; frame < 3 * rate; ++frame)
            {
                const auto reel = ReelSling(line, offset, travel, step, 1.0f, steer);
                if (reel.release)
                {
                    released = true;
                    break;
                }
                travel = StepFlight(flight, {}, {}, {1.0f, steer}, travel, facing, reel.acceleration, step);
                offset = Subtract(offset, Scale(travel, step));
            }
            const float exitHeading = std::atan2(travel.x, travel.z) / kRadians;
            std::printf("%d Hz steer %.0f, pull %.2f s, closest %.1f m, turn %.1f deg, exit %.1f m/s.\n",
                        rate, steer, line.elapsed, line.closest, exitHeading, Speed(travel));
            passed &= Check(released && line.elapsed > 0.6f && line.closest < 40.0f && Speed(travel) > 20.0f,
                            "A flare above a distant ground anchor should still reel in and gain speed.");
            passed &= Check(exitHeading > 0.0f && previousHeading - exitHeading > 8.0f,
                            "Steering across a taut line should change the exit heading in the requested direction.");
            previousHeading = exitHeading;
        }

        Flight flareTurn;
        Velocity heading{0.0f, 3.32f, -23.25f};
        float angle = 0.0f;
        float leftBank = 0.0f;
        for (int frame = 0; frame < 12 * rate; ++frame)
        {
            const auto previous = heading;
            heading = StepFlight(flareTurn, {}, {}, {1.0f, -1.0f}, heading, facing, {}, step);
            angle += std::atan2(previous.z * heading.x - previous.x * heading.z,
                                previous.x * heading.x + previous.z * heading.z);
            leftBank = std::min(leftBank, flareTurn.bank);
        }
        passed &= Check(leftBank < -20.0f * kRadians && std::abs(flareTurn.bank) < 1.0f * kRadians &&
                        angle > 30.0f * kRadians && angle < 120.0f * kRadians,
                        "Holding back and left should bank left and lose turn authority during the flare.");

        for (const auto target : {Velocity{-34.4f, -29.38f, -34.35f}, Velocity{45.0f, 0.0f, 0.0f}})
        {
            Sling sling;
            Flight pass;
            auto offset = target;
            Velocity travel{3.8f, -3.83f, 12.3f};
            bool released = false;
            for (int frame = 0; frame < 3 * rate; ++frame)
            {
                const auto reel = ReelSling(sling, offset, travel, step);
                if (reel.release)
                {
                    released = true;
                    break;
                }
                travel = StepFlight(pass, {}, {}, {}, travel, facing, reel.acceleration, step);
                offset = Subtract(offset, Scale(travel, step));
            }
            std::printf("%d Hz, anchor %.1f m, release %.1f m, exit %.1f m/s, heading change %.1f deg in flare.\n",
                        rate, Speed(target), Speed(offset), Speed(travel), angle / kRadians);
            passed &= Check(released && Speed(offset) < Speed(target) * 0.55f && Speed(travel) > 20.0f &&
                            Dot(target, travel) > 0.0f,
                            "A side or rear grapple should close distance and release with exit speed.");
        }
    }

    for (float direction : {-1.0f, 1.0f})
    {
        CameraAxes axes{{0.0f, 0.0f}, -85.0f, 85.0f, -25.0f, 45.0f};
        axes.FreeYaw();
        float fields[6]{};
        std::memcpy(fields, &axes, sizeof(fields));
        for (int i = 0; i < 270; ++i)
        {
            fields[0] += direction;
            fields[1] += direction;
            for (int axis = 0; axis < 2; ++axis)
            {
                const float low = fields[2 + 2 * axis];
                const float high = fields[3 + 2 * axis];
                if (high > low)
                    fields[axis] = std::clamp(fields[axis], low, high);
            }
        }
        passed &= Check(fields[0] == direction * 270.0f && fields[1] == (direction < 0.0f ? -25.0f : 45.0f),
                        "Freefall should allow horizontal look past the stock stop and preserve pitch limits.");
    }

    Flight braking;
    const Controls airBrake{0.0f, 0.0f, true, false};
    auto braked = fromChute;
    for (int frame = 0; frame < 90; ++frame)
        braked = StepFlight(braking, {}, {}, airBrake, braked, facing, {}, dt);
    passed &= Check(!BrakedOut({}, {}, braking, airBrake, fromChute, false) &&
                    BrakedOut({}, {}, braking, airBrake, braked, false) &&
                    !BrakedOut({}, {}, braking, {}, braked, false),
                    "Air brake should end the glide only once speed is lost.");
    passed &= Check(BrakedOut({}, {}, braking, airBrake, {0.0f, 0.0f, 7.0f}, true) &&
                    !BrakedOut({}, {}, braking, airBrake, {0.0f, 0.0f, 7.0f}, false),
                    "Braking on a supporting surface should allow a walk-out before a midair stall.");

    const Velocity start{0.0f, -4.0f, 32.0f};
    Flight normal;
    const auto disabled = StepFlight(normal, {}, {}, {0.0f, 0.0f, false, true}, start, {}, {}, dt);
    const auto unpowered = StepFlight(normal, {}, {}, {}, start, {}, {}, dt);
    passed &= Check(Speed(Subtract(disabled, unpowered)) == 0.0f && normal.charge == 1.0f,
                    "The boost key should have no effect when the booster is disabled.");

    Booster booster;
    booster.enabled = true;
    booster.duration = 1.0f;
    booster.recharge = 2.0f;
    Flight powered;
    auto velocity = start;
    for (int i = 0; i < 45; ++i)
        velocity = StepFlight(powered, {}, booster, {0.0f, 0.0f, true, true}, velocity, {}, {}, dt);
    passed &= Check(velocity.y > 18.0f && powered.charge < 0.3f,
                    "Brake and boost should climb while consuming the boost reserve.");
    for (int i = 0; i < 75; ++i)
        velocity = StepFlight(powered, {}, booster, {0.0f, 0.0f, true, true}, velocity, {}, {}, dt);
    passed &= Check(powered.empty && powered.charge == 0.0f, "Holding an empty booster should not recharge it.");
    for (int i = 0; i < 75; ++i)
        velocity = StepFlight(powered, {}, booster, {}, velocity, {}, {}, dt);
    passed &= Check(!powered.empty && powered.charge > 0.6f, "Releasing boost should recharge the reserve.");

    Velocity floor{0.0f, -18.0f, 34.0f};
    const bool landed = ResolveContact(floor, {{0.0f, 1.0f, 0.0f}, 0.03f, true}, dt);
    passed &= Check(landed && floor.y == 0.0f && floor.z > 0.0f,
                    "Hard floor contact should cut inward speed and keep some glide along the surface.");
    Velocity graze{6.0f, -2.0f, 40.0f};
    const bool clipped = ResolveContact(graze, {{-1.0f, 0.0f, 0.0f}, 0.0f, true}, dt);
    passed &= Check(!clipped && graze.x == 0.0f && graze.z == 40.0f,
                    "A shallow wall graze should retain tangential speed.");
    passed &= Check(CanGlide(true, kFlyingState), "Controlled freefall can use the Havok Flying state.");
    passed &= Check(!CanGlide(false, 2) && !CanGlide(false, kFlyingState),
                    "Havok airborne states alone must not enable flight during ragdoll.");
    passed &= Check(!CanGlide(true, 0), "Ground physics must stop flight even if the animation has not changed.");

    const Velocity beforeWall{18.0f, -3.0f, 12.0f};
    const Contact wall{{-1.0f, 0.0f, 0.0f}, 0.05f, true};
    passed &= Check(ObservedImpactSpeed(beforeWall, beforeWall, wall, dt) == 0.0f,
                    "A predicted ray hit should leave the glide active until the native controller loses speed.");
    auto blocked = beforeWall;
    passed &= Check(ObservedImpactSpeed(beforeWall, {0.0f, -3.0f, 12.0f}, wall, dt) == 18.0f &&
                    ResolveContact(blocked, {wall.normal, 0.0f, true}, dt) &&
                    blocked.x == 0.0f && blocked.z > 0.0f,
                    "An observed hard collision should end flight and retain tangential motion.");
    const Contact ground{{0.0f, 1.0f, 0.0f}, 0.08f, true};
    const float diveSpeed = ObservedImpactSpeed({12, -34, 0}, {12, 0, 0}, ground, dt);
    const float slam = ObservedImpactSpeed({34, 0, 12}, {0, 0, 12}, wall, dt);
    passed &= Check(diveSpeed == slam && ImpactHealth(100, 100, 100, diveSpeed, 1) == 25,
                    "Head-on wall and ground impacts at 34 m/s should cost 75% health.");
    const float clip = ObservedImpactSpeed({6, 0, 40}, {0, 0, 40}, wall, dt);
    passed &= Check(ImpactHealth(100, 100, 100, clip, 1) == 95 &&
                    ImpactHealth(100, 100, 100, 4, 1) == 100,
                    "Only speed into the surface above the graze threshold should cost health.");
    passed &= Check(ImpactHealth(80, 100, 100, diveSpeed, 1) == 25 &&
                    ImpactHealth(20, 100, 100, diveSpeed, 1) == 20 &&
                    ImpactHealth(80, 100, 100, diveSpeed, 0) == 80,
                    "Credit native damage without healing or overriding the disabled multiplier.");
    passed &= Check(ImpactHealth(200, 200, 200, 60, 1) == 2 &&
                    ImpactHealth(0, 200, 200, 60, 1) == 0,
                    "Extra damage should leave 1% health and never revive a dead player.");
    Velocity skim{0, -9, 40};
    passed &= Check(!ResolveContact(skim, {ground.normal, 0, true}, dt) && skim.z == 40,
                    "Shallow ground contact should preserve forward flight.");
    PhysicsObservation observation;
    observation.Observe(2, 100);
    passed &= Check(!observation.Ready(), "One Havok step should not arm the controller.");
    observation.Observe(1, 101);
    passed &= Check(!observation.Ready(), "Steps from different threads should not arm the controller.");
    observation.Observe(2, 101);
    passed &= Check(observation.Ready() && observation.state == 2 && observation.thread == 101,
                    "The controller should use the latest state published by the same physics thread.");
    return passed ? 0 : 1;
}
