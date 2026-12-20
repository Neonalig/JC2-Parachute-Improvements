#include "JC2Settings.h"
#include "Momentum.h"
#include "Rope.h"
#include "GlideEnergy.h"

#include <Windows.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <intrin.h>

#include "FlightHooks.h"
#include "FineAim.h"
#include "SkinThrusters.h"
#include "JC2Controls.h"
#include "JC2Hooks.h"

namespace
{

constexpr ULONGLONG kHandoffWindowMs = 100;
constexpr ULONGLONG kTraceWindowMs = 1500;
constexpr ULONGLONG kTraceIntervalMs = 100;
constexpr DWORD kAnimatedParachuteVtableRva = 0xAB4224;
constexpr DWORD kCanopyCloseSlotRva = kAnimatedParachuteVtableRva + 0x1C;
constexpr DWORD kCanopyLaunchSlotRva = 0xAC2FF4;
constexpr DWORD kReadAnchorRva = 0x278000;
constexpr DWORD kParachuteExitCallerRva = 0x23A7D4;
constexpr DWORD kCharacterEventRva = 0x33F7F0;
constexpr DWORD kReelHookHitEventRva = 0xD96B7C;
constexpr DWORD kReelUpperHookHitRva = 0xD968A8;
constexpr DWORD kParachuteToFreefallStateRva = 0xD96DCC;
constexpr unsigned kMoveForwardAction = 0x1E;
constexpr unsigned kMoveBackwardAction = 0x1F;
constexpr unsigned kFireGrappleAction = 0x51;
constexpr jc2::Control kCrouch{0x24, 53, VK_LCONTROL};
constexpr BYTE kHeld = 3;
constexpr float kReelHandoffSeconds = 0.9f;
constexpr float kReelRetrySeconds = 0.04f;
using CloseCanopy = void(__thiscall*)(void*);
using CanopyLaunch = void(__thiscall*)(void*, const void*);
using DeleteWire = void*(__thiscall*)(void*, unsigned);
using InputAmount = float(__thiscall*)(const void*);
constexpr unsigned kFlyingState = 4;

enum class Mode
{
    PreRelease,
    Native,
    Threshold,
    GlideCarry
};

struct Handoff
{
    void* character;
    Velocity beforeDetach;
    Velocity submitted;
    ULONGLONG submittedAt;
    unsigned launchId;
    bool pendingSample;
    bool pendingGlide;
    bool traceActive;
    bool traceSample;
    ULONGLONG nextTraceMs;
    ULONGLONG traceElapsedMs;
    float traceInput;
    float traceIntegrated;
    float previousOutput;
};

struct PhysicsTrace
{
    void* context;
    unsigned launchId;
    ULONGLONG startedAt;
    ULONGLONG commandAt;
    ULONGLONG nextSampleMs;
    Velocity command;
    bool commandPending;
    bool sawFlying;
    const void* canopy;
    bool braking{};
};

struct GlideRopeStep
{
    const BYTE* character;
    const void* canopy;
    void* device;
    const void* wire;
    Velocity velocity;
    Velocity toAnchor;
    float pitch;
    bool cutRequested;
    bool applied;
    bool release;
    bool apex;
};

struct TrackedRope
{
    const void* canopy;
    const void* wire;
    Velocity anchor;
    Velocity normal;
    unsigned surface;
    RopeState state;
    bool deferredRelease;
    const BYTE* owner;
    void* device;
    ULONGLONG startedAt;
    bool manualCut;
    bool reportedAngleRelease;
};

struct ReelHandoff
{
    TrackedRope rope;
    ULONGLONG queuedAt;
    float secondsLeft;
    float retryInSeconds;
    unsigned attemptedState;
    bool attempted;
    bool reattached;
};
SRWLOCK physicsTraceLock = SRWLOCK_INIT;
PhysicsTrace physicsTrace{};
std::atomic<Mode> mode{Mode::GlideCarry};
std::atomic<bool> ropeEnabled{};
std::atomic<bool> nativeReelIn{true};
std::atomic<bool> balancedGlideRequested{true};
std::atomic<bool> releaseCloseGrapple{true};
std::atomic<bool> airBrake{true};
std::atomic<float> airBrakeCutSpeed{8.0f};
thread_local Handoff handoff{};
thread_local float glideTimestep;
thread_local GlideRopeStep ropeStep{};
thread_local const BYTE* glideInputCharacter;
thread_local const TrackedRope* replayingAnchor;
SRWLOCK ropeLock = SRWLOCK_INIT;
TrackedRope trackedRope{};
ReelHandoff reelHandoff{};
TrackedRope transferredReel{};
SRWLOCK glideEnergyLock = SRWLOCK_INIT;
const void* energyCanopy;
GlideEnergy glideEnergy{};

std::atomic<DWORD> controllerThread{};

bool canopyInstalled;
bool canopyAttempted;
bool wireTraceAttempted;
thread_local bool glideReelAllowed;
const BYTE* __fastcall ReadRopePitch(void* input, void*, unsigned action);
const BYTE* __fastcall ReadChuteCommand(void* input, void*, unsigned action);
void MarkManualCut(const BYTE* owner);
const BYTE* FixedPlayerWire(const void* device, const BYTE* owner);
Velocity* CaptureRopeAnchor(void* device, Velocity* anchor);
float SubmitGlideVelocity(void* character, Velocity velocity, float brakeLimit);
FixedAnchor ToAnchor(const TrackedRope& rope)
{
    return {rope.wire, rope.anchor, rope.normal, rope.surface, rope.owner, rope.device, rope.startedAt};
}
bool BalancedGlideActive()
{
    return ropeEnabled && balancedGlideRequested;
}

bool SettingsPath(wchar_t (&path)[MAX_PATH])
{
    return jc2::GameSettingsPath(path, "jc2.parachute-improvements", L"JC2ParachuteMomentumFix.ini");
}

/// One snapshot of the saved [Momentum] values.
struct Settings
{
    Mode mode;
    bool rope;
    bool nativeReelIn;
    bool airBrake;
    float airBrakeCutSpeed;
    bool releaseCloseGrapple;
    bool balancedGlide;
    bool logging;
    bool knownMode;
    bool fineAim;
    bool skinThrusters;

    bool operator==(const Settings& other) const
    {
        return mode == other.mode && rope == other.rope && nativeReelIn == other.nativeReelIn &&
               airBrake == other.airBrake && airBrakeCutSpeed == other.airBrakeCutSpeed &&
               releaseCloseGrapple == other.releaseCloseGrapple && balancedGlide == other.balancedGlide &&
               logging == other.logging && fineAim == other.fineAim &&
               skinThrusters == other.skinThrusters;
    }
};

jc2::LiveSettings liveSettings{"jc2.parachute-improvements"};
Settings appliedSettings{};
Settings pendingSettings{};
bool settingsPending;

const char* ModeName(Mode value)
{
    switch (value)
    {
    case Mode::Native: return "Native";
    case Mode::PreRelease: return "PreRelease";
    case Mode::Threshold: return "Threshold";
    default: return "GlideCarry";
    }
}

Settings ReadSettings(const wchar_t* path)
{
    Settings settings{};
    settings.rope = GetPrivateProfileIntW(L"Momentum", L"RopeGrapple", 0, path) == 1;
    settings.nativeReelIn = GetPrivateProfileIntW(L"Momentum", L"NativeReelIn", 1, path) == 1;
    settings.airBrake = GetPrivateProfileIntW(L"Momentum", L"AirBrake", 1, path) == 1;
    settings.airBrakeCutSpeed = static_cast<float>(std::clamp(
        static_cast<int>(GetPrivateProfileIntW(L"Momentum", L"AirBrakeCutSpeed", 8, path)), 3, 20));
    settings.balancedGlide = GetPrivateProfileIntW(L"Momentum", L"BalancedGlide", 1, path) == 1;
    settings.releaseCloseGrapple = GetPrivateProfileIntW(L"Momentum", L"ReleaseCloseGrapple", 1, path) == 1;
    settings.fineAim = GetPrivateProfileIntW(L"Momentum", L"ParachuteFineAim", 0, path) == 1;
    settings.skinThrusters = GetPrivateProfileIntW(L"Momentum", L"SkinThrusters", 1, path) == 1;
    settings.logging = jc2::logging::Enabled(path, L"Momentum");

    wchar_t value[32];
    GetPrivateProfileStringW(L"Momentum", L"Mode", L"GlideCarry", value, ARRAYSIZE(value), path);
    settings.knownMode = true;
    if (_wcsicmp(value, L"Native") == 0)
        settings.mode = Mode::Native;
    else if (_wcsicmp(value, L"PreRelease") == 0)
        settings.mode = Mode::PreRelease;
    else if (_wcsicmp(value, L"Threshold") == 0)
        settings.mode = Mode::Threshold;
    else
    {
        settings.mode = Mode::GlideCarry;
        settings.knownMode = _wcsicmp(value, L"GlideCarry") == 0;
    }
    return settings;
}

/// Publishes every gameplay value in one snapshot to the hook threads.
void StoreSettings(const Settings& settings)
{
    mode = settings.mode;
    ropeEnabled = settings.rope;
    nativeReelIn = settings.nativeReelIn;
    airBrake = settings.airBrake;
    airBrakeCutSpeed = settings.airBrakeCutSpeed;
    releaseCloseGrapple = settings.releaseCloseGrapple;
    balancedGlideRequested = settings.balancedGlide;
    parachuteFineAim = settings.fineAim;
    skinThrusters = settings.skinThrusters;
    appliedSettings = settings;
}

void LogSettings(const char* prefix, const Settings& settings)
{
    if (!settings.knownMode)
        Log("Unrecognized momentum mode. Using GlideCarry.\r\n");
    char line[256];
    std::snprintf(line, sizeof(line),
                  "%s: mode %s, rope grapple %u, native reel in %u, air brake %u, cut speed %.0f m/s, "
                  "release close grapple %u, balanced glide %u, parachute fine aim %u, thrusters with skins %u, logging %u.\r\n",
                  prefix, ModeName(settings.mode), settings.rope, settings.nativeReelIn, settings.airBrake,
                  settings.airBrakeCutSpeed, settings.releaseCloseGrapple, settings.balancedGlide, settings.fineAim, settings.skinThrusters,
                  settings.logging);
    Log(line);
}

void LoadSettings()
{
    wchar_t path[MAX_PATH];
    const auto settings = SettingsPath(path) ? ReadSettings(path) : Settings{Mode::GlideCarry, false, true, true, 8.0f,
                                                                           true, true, false, true, false, true};
    OpenLog(L"JC2ParachuteMomentumFix.log", settings.logging);
    StoreSettings(settings);
    LogSettings("Loaded settings", settings);
}

const void* GetCanopy(const BYTE* character)
{
    const auto* owner = character - kCharacterInterfaceOffset;
    const auto* actions = ReadField<const BYTE*>(owner, 0x484);
    const auto* parachute = actions ? ReadField<const BYTE*>(actions, 0xCC) : nullptr;
    return parachute && ReadField<const BYTE*>(parachute, 0) == image + kAnimatedParachuteVtableRva
               ? parachute : nullptr;
}

TrackedRope TakeRope(const void* canopy)
{
    AcquireSRWLockExclusive(&ropeLock);
    TrackedRope rope{};
    if (trackedRope.wire && trackedRope.canopy == canopy)
    {
        rope = trackedRope;
        trackedRope = {};
    }
    ReleaseSRWLockExclusive(&ropeLock);
    return rope;
}

void EndGlide(void* canopy, const char* event, const void* caller)
{
    if (BalancedGlideActive())
    {
        AcquireSRWLockExclusive(&glideEnergyLock);
        if (energyCanopy == canopy)
        {
            energyCanopy = nullptr;
            glideEnergy = {};
        }
        ReleaseSRWLockExclusive(&glideEnergyLock);
    }
    const auto rope = TakeRope(canopy);
    const auto callerRva = reinterpret_cast<std::uintptr_t>(caller) - reinterpret_cast<std::uintptr_t>(image);
    if (nativeReelIn && rope.wire && rope.manualCut && callerRva == kParachuteExitCallerRva &&
        (ropeEnabled || GetTickCount64() - rope.startedAt < 500))
    {
        AcquireSRWLockExclusive(&ropeLock);
        const auto now = GetTickCount64();
        reelHandoff = {rope, now, kReelHandoffSeconds, 0.0f, 0, false, false};
        ReleaseSRWLockExclusive(&ropeLock);
        Log("Parachute exit queued the live anchor for the native reel.\r\n");
    }
    AcquireSRWLockExclusive(&physicsTraceLock);
    const bool carryWasActive = physicsTrace.canopy == canopy;
    if (carryWasActive)
        physicsTrace.canopy = nullptr;
    ReleaseSRWLockExclusive(&physicsTraceLock);
    if (LoggingEnabled() && (rope.wire || carryWasActive))
    {
        char line[136];
        std::snprintf(line, sizeof(line), "Native canopy %s at %lu ms (caller RVA %08lX, rope active %u, manual cut %u).\r\n",
                      event, GetTickCount(), static_cast<unsigned long>(callerRva),
                      static_cast<unsigned>(rope.wire != nullptr), static_cast<unsigned>(rope.manualCut));
        Log(line);
    }
}

std::atomic<const void*> nextClose;
std::atomic<const void*> nextCloseNow;
std::atomic<const void*> nextLaunch;

void __fastcall CloseTrackedCanopy(void* canopy)
{
    const jc2::HandlerScope handler("ParachuteMomentumFix::CloseTrackedCanopy");
    EndGlide(canopy, "close", _ReturnAddress());
    reinterpret_cast<CloseCanopy>(const_cast<void*>(nextClose.load()))(canopy);
}

void __fastcall CloseTrackedCanopyNow(void* canopy)
{
    const jc2::HandlerScope handler("ParachuteMomentumFix::CloseTrackedCanopyNow");
    EndGlide(canopy, "immediate close", _ReturnAddress());
    reinterpret_cast<CloseCanopy>(const_cast<void*>(nextCloseNow.load()))(canopy);
}

bool CarryCanopyVelocity(void* context, BYTE* input, Velocity& requested)
{
    const jc2::HandlerScope handler("ParachuteMomentumFix::CarryCanopyVelocity");
    if (mode != Mode::GlideCarry || ReadField<unsigned>(context, 0x10) != kFlyingState ||
        !ReadField<BYTE>(input, 0x40))
        return false;

    AcquireSRWLockExclusive(&physicsTraceLock);
    const auto trace = physicsTrace;
    if (trace.context == context)
        physicsTrace.commandPending = false;
    ReleaseSRWLockExclusive(&physicsTraceLock);
    if (trace.context != context || !trace.canopy || trace.commandPending || trace.braking)
        return false;
    requested = ReadField<Velocity>(input, 0x10);
    auto command = requested;
    if (!KeepIncomingGlide(command, ReadField<Velocity>(input, 0xA0)))
        return false;
    std::memcpy(input + 0x10, &command, sizeof(command));
    return true;
}

void __cdecl CarryPhysics(jc2::HookCallV1* call)
{
    auto* context = jc2::HookArg<void*>(call, 0);
    auto* input = jc2::HookArg<BYTE*>(call, 1);
    Velocity requested{};
    const bool restore = context && input && call->args[2] && CarryCanopyVelocity(context, input, requested);
    call->next(call);
    if (restore)
        std::memcpy(input + 0x10, &requested, sizeof(requested));
}

bool RegisterPhysics()
{
    // The wingsuit's launch and glide wrap the canopy carry.
    static constexpr jc2::HookLinkV1 links[]{{jc2::HookRelation::After, "jc2.wingsuit"}};
    bool registered = true;
    for (unsigned i = 0; i < std::size(jc2::kHavokStepSites); i += 2)
    {
        const jc2::HookRegistrationV1 registration{jc2::kHavokStepSites[i], "jc2.parachute-improvements",
            &CarryPhysics, nullptr, links, static_cast<std::uint32_t>(std::size(links)), 0};
        registered = jc2::RegisterHook(registration) && registered;
    }
    return registered;
}

bool AdjustLaunchVelocity(void* character, Velocity& velocity)
{
    if (handoff.character != character || !handoff.pendingSample)
        return false;

    handoff.pendingSample = false;
    const float afterDetach = LoggingEnabled() ? HorizontalSpeed(velocity) : 0.0f;
    bool replaced = false;
    if (mode == Mode::PreRelease)
        replaced = UseHorizontalSample(velocity, handoff.beforeDetach);
    else if (mode == Mode::Threshold)
        replaced = RestoreHorizontal(velocity, handoff.beforeDetach);
    if (!LoggingEnabled())
        return replaced;

    char line[192];
    std::snprintf(line, sizeof(line),
                  "Launch horizontal speed: before release %.2f, native %.2f, used %.2f%s.\r\n",
                  HorizontalSpeed(handoff.beforeDetach), afterDetach, HorizontalSpeed(velocity),
                  replaced ? " (pre-release sample)" : "");
    Log(line);
    return replaced;
}

void CommitCanopyLaunch(void* character, Velocity velocity)
{
    if (AdjustLaunchVelocity(character, velocity))
        reinterpret_cast<WriteVelocity>(image + kWriteVelocityRva)(character, &velocity);
    handoff.character = character;
    handoff.submitted = velocity;
    handoff.submittedAt = LoggingEnabled() || mode == Mode::Threshold ? GetTickCount64() : 0;
    handoff.pendingGlide = LoggingEnabled() || mode == Mode::Threshold;
    handoff.traceActive = LoggingEnabled();
    handoff.traceSample = false;
    handoff.nextTraceMs = 0;
    handoff.previousOutput = LoggingEnabled() ? HorizontalSpeed(velocity) : 0.0f;
    const auto* physics = ReadField<const BYTE*>(character, kPhysicsCharacterOffset);
    auto* context = physics ? ReadField<void*>(physics, kHavokContextOffset) : nullptr;
    const auto* canopy = GetCanopy(static_cast<const BYTE*>(character));
    if (context && canopy && mode == Mode::GlideCarry)
    {
        AcquireSRWLockExclusive(&physicsTraceLock);
        handoff.launchId = physicsTrace.launchId + 1;
        physicsTrace = {context, handoff.launchId, handoff.submittedAt, handoff.submittedAt, 0,
                        velocity, true, false, canopy};
        ReleaseSRWLockExclusive(&physicsTraceLock);
    }
}

void __fastcall UpdateCanopyLaunch(void* launch, void*, const void* playerRef)
{
    const jc2::HandlerScope handler("ParachuteMomentumFix::UpdateCanopyLaunch");
    const auto native = reinterpret_cast<CanopyLaunch>(const_cast<void*>(nextLaunch.load()));
    const auto* owner = FindLocalPlayer().owner;
    const auto* character = playerRef ? ReadField<const BYTE*>(playerRef, 0) : nullptr;
    if (!owner || character != owner + kCharacterInterfaceOffset)
    {
        native(launch, playerRef);
        return;
    }

    auto* controlled = const_cast<BYTE*>(character);
    const auto read = reinterpret_cast<ReadVelocity>(image + kReadVelocityRva);
    handoff = {};
    handoff.character = controlled;
    handoff.pendingSample = LoggingEnabled() || mode == Mode::PreRelease || mode == Mode::Threshold;
    if (handoff.pendingSample)
        read(controlled, &handoff.beforeDetach);
    native(launch, playerRef);
    if (FindLocalPlayer().owner == owner && GetCanopy(character))
    {
        Velocity velocity{};
        read(controlled, &velocity);
        CommitCanopyLaunch(controlled, velocity);
    }
}

void BeginGlideStep()
{
    const auto* clock = ReadField<const BYTE*>(image, kGameClockSlotRva);
    const float timestep = clock
        ? reinterpret_cast<ReadTimestep>(image + kReadTimestepRva)(const_cast<BYTE*>(clock) + 4, false)
        : 0.0f;
    if (ropeEnabled)
    {
        ropeStep = {};
        glideInputCharacter = nullptr;
    }
    glideTimestep = timestep;
}

void ReadFirstGlideVelocity(void* character, Velocity* velocity)
{
    reinterpret_cast<ReadVelocity>(image + kReadVelocityRva)(character, velocity);
    if (ropeEnabled)
    {
        ropeStep.character = static_cast<const BYTE*>(character);
        ropeStep.velocity = *velocity;
    }
    handoff.traceSample = false;
    if (handoff.character == character && handoff.traceActive)
    {
        handoff.traceElapsedMs = GetTickCount64() - handoff.submittedAt;
        handoff.traceActive = handoff.traceElapsedMs <= kTraceWindowMs;
        if (LoggingEnabled() && handoff.traceActive && handoff.traceElapsedMs >= handoff.nextTraceMs)
        {
            handoff.traceSample = true;
            handoff.traceInput = HorizontalSpeed(*velocity);
        }
    }

    if (handoff.character == character && handoff.pendingGlide)
    {
        handoff.pendingGlide = false;
        const ULONGLONG elapsed = GetTickCount64() - handoff.submittedAt;
        const float native = LoggingEnabled() ? HorizontalSpeed(*velocity) : 0.0f;
        const bool restored = mode == Mode::Threshold && elapsed <= kHandoffWindowMs &&
                              RestoreHorizontal(*velocity, handoff.submitted);
        if (restored)
            reinterpret_cast<WriteVelocity>(image + kWriteVelocityRva)(character, velocity);
        if (!LoggingEnabled())
            return;

        char line[208];
        std::snprintf(line, sizeof(line),
                      "First glide horizontal speed: launch %.2f, observed %.2f, used %.2f. "
                      "Elapsed %llu ms, game timestep %.3f ms%s.\r\n",
                      HorizontalSpeed(handoff.submitted), native, HorizontalSpeed(*velocity), elapsed,
                      glideTimestep * 1000.0, restored ? " (restored)" : "");
        Log(line);
    }
}

void ReleaseCloseSlingshot(const BYTE* owner, void* device, void* input)
{
    if (!device || !input || !FixedPlayerWire(device, owner) || !InParachute(owner) ||
        !GetCanopy(owner + kCharacterInterfaceOffset) || InNativeReel(MovementState(owner)))
    {
        return;
    }

    Velocity anchor{};
    reinterpret_cast<ReadAnchor>(image + kReadAnchorRva)(device, &anchor);
    const auto position = ReadField<Velocity>(owner, 0x18C);
    const float distance = std::hypot(anchor.x - position.x, anchor.y - position.y, anchor.z - position.z);
    if (!InsideSlingshotBreakDistance(distance) || FocusedSimulationStep() <= 0.0f)
        return;

    // Preserve a pending shot and the native Reel In or chute-cut transition.
    const auto read = reinterpret_cast<InputAction>(image + kInputActionRva);
    constexpr unsigned commands[]{kChuteAction, kFireGrappleAction, kReelInAction};
    for (const auto action : commands)
    {
        const auto* state = read(input, action);
        const auto phase = state ? ReadField<BYTE>(state, 3) & 7u : 0u;
        if (phase == kPressed || phase == kHeld)
            return;
    }

    reinterpret_cast<ReleaseWire>(image + kReleaseWireRva)(device);
    if (LoggingEnabled())
    {
        char line[96];
        std::snprintf(line, sizeof(line), "Released the parachute slingshot %.2f m from the anchor.\r\n", distance);
        Log(line);
    }
}

void TraceThrusters(const void* canopy, const Velocity& incoming, const Velocity& native)
{
    const auto* thrusters = ReadField<const void*>(canopy, 0x6C);
    if (!thrusters || ReadField<unsigned>(thrusters, 0x18) != 1)
        return;

    thread_local ULONGLONG nextSample;
    const auto now = GetTickCount64();
    if (now < nextSample)
        return;

    nextSample = now + 250;
    char line[176];
    std::snprintf(line, sizeof(line),
                  "DLC thrusters: step %.2f ms, force %.2f, horizontal %.2f to %.2f m/s, vertical %.2f to %.2f m/s.\r\n",
                  glideTimestep * 1000.0, ReadField<float>(thrusters, 0x1C), HorizontalSpeed(incoming),
                  HorizontalSpeed(native), incoming.y, native.y);
    Log(line);
}

void UpdateCanopyGlide(void* glide, const void* playerRef, void* input, bool wingsuitCut, bool suppressReel)
{
    const jc2::HandlerScope handler("ParachuteMomentumFix::UpdateCanopyGlide");
    const auto native = reinterpret_cast<CanopyGlide>(const_cast<void*>(nextGlide.load()));
    const auto player = FindLocalPlayer();
    const auto* character = playerRef ? ReadField<const BYTE*>(playerRef, 0) : nullptr;
    if (!player.owner || character != player.owner + kCharacterInterfaceOffset)
    {
        native(glide, playerRef, input);
        return;
    }

    if (!canopyInstalled)
    {
        const OverrideActionPhase command(input, kChuteAction, kPressed, wingsuitCut);
        const OverrideActionPhase reel(input, kReelInAction, 0, suppressReel);
        native(glide, playerRef, input);
        return;
    }

    BeginGlideStep();
    auto* controlled = const_cast<BYTE*>(character);
    Velocity original{};
    ReadFirstGlideVelocity(controlled, &original);
    auto* actions = LocalInput(player.owner);
    glideReelAllowed = nativeReelIn && !suppressReel;
    const auto read = reinterpret_cast<InputAction>(image + kInputActionRva);
    if (ropeEnabled && actions)
        ReadRopePitch(actions, nullptr, kMoveForwardAction);

    auto* device = const_cast<void*>(player.device);
    if (releaseCloseGrapple && !wingsuitCut && !suppressReel)
        ReleaseCloseSlingshot(player.owner, device, input);
    const auto* cut = actions ? ReadChuteCommand(actions, nullptr, kChuteAction) : nullptr;
    const bool manual = !wingsuitCut && !suppressReel && Pressed(cut);
    // Stock pull can discard the fixed endpoint inside the native cut.
    const bool stockCut = manual && !ropeEnabled && nativeReelIn && actions && !Pressed(read(actions, kFireGrappleAction));
    if ((ropeEnabled || stockCut) && actions && device && FixedPlayerWire(device, player.owner))
    {
        Velocity anchor{};
        ropeStep.character = character;
        CaptureRopeAnchor(device, &anchor);
        if (manual && ropeStep.wire)
            MarkManualCut(player.owner);
    }
    static const auto* controls = jc2::GetControls();
    static thread_local const void* brakingCanopy{};
    static thread_local float brakeSpeed{};
    const auto* openCanopy = GetCanopy(character);
    const bool brake = airBrake && !manual && !wingsuitCut && !suppressReel && openCanopy &&
        actions && controls && (!device || !LivePlayerWire(device, player.owner)) &&
        (controls->held(input, kCrouch) || controls->held(actions, kCrouch)) && FocusedSimulationStep() > 0.0f;
    const bool brakeCut = brake && brakingCanopy == openCanopy && brakeSpeed <= airBrakeCutSpeed;
    if (!brake)
        brakingCanopy = nullptr;
    else if (brakingCanopy != openCanopy)
    {
        brakingCanopy = openCanopy;
        brakeSpeed = HorizontalSpeed(original);
        Log("Parachute air brake engaged.\r\n");
    }

    {
        const bool ropeCut = manual && cut != read(actions, kChuteAction);
        const OverrideActionPhase chute(input, kChuteAction, kPressed, wingsuitCut || ropeCut || brakeCut);
        const OverrideActionPhase reel(input, kReelInAction, 0, !glideReelAllowed);
        if (wingsuitCut)
            Log(chute.Applied() ? "Wingsuit sent the parachute command through the native glide input.\r\n"
                                : "Wingsuit could not access the native glide parachute action.\r\n");
        native(glide, playerRef, input);
    }
    const auto* canopy = FindLocalPlayer().owner == player.owner ? GetCanopy(character) : nullptr;
    if (canopy)
    {
        if (!manual && ropeStep.wire && !ReadField<const void*>(device, 0x128))
        {
            AcquireSRWLockShared(&ropeLock);
            const auto rope = trackedRope;
            ReleaseSRWLockShared(&ropeLock);
            if (rope.device == device && rope.wire == ropeStep.wire && rope.state.length > 0.0f)
            {
                if (const auto* rebuilt = ReattachForNativeReel(ToAnchor(rope)))
                {
                    AcquireSRWLockExclusive(&ropeLock);
                    if (trackedRope.wire == rope.wire && trackedRope.device == device)
                        trackedRope.wire = rebuilt;
                    ReleaseSRWLockExclusive(&ropeLock);
                    ropeStep.wire = rebuilt;
                }
            }
        }
        Velocity velocity{};
        reinterpret_cast<ReadVelocity>(image + kReadVelocityRva)(controlled, &velocity);
        if (LoggingEnabled())
            TraceThrusters(canopy, original, velocity);
        const float speed = SubmitGlideVelocity(controlled, velocity, brake ? brakeSpeed : -1.0f);
        if (brake)
            brakeSpeed = speed;
    }
    else
    {
        brakingCanopy = nullptr;
        if (brakeCut)
            Log("Parachute air brake reached cut speed and closed the canopy.\r\n");
    }
    glideInputCharacter = nullptr;
    ropeStep = {};
}

const BYTE* __fastcall ReadRopePitch(void* input, void*, unsigned action)
{
    const jc2::HandlerScope handler("ParachuteMomentumFix::ReadRopePitch");
    const auto read = reinterpret_cast<InputAction>(image + kInputActionRva);
    const auto amount = reinterpret_cast<InputAmount>(image + kInputAmountRva);
    const auto* forward = read(input, action);
    if (action != kMoveForwardAction || !forward)
        return forward;

    const float forwardAmount = amount(forward);
    const auto* backward = read(input, kMoveBackwardAction);
    const auto* settings = ReadField<const void*>(image, kInputSettingsSlotRva);
    const bool inverted = settings && ReadField<DWORD>(settings, 0x8C + 0x26 * sizeof(DWORD)) != 0;
    const float pitch = forwardAmount - (backward ? amount(backward) : 0.0f);
    ropeStep.pitch = inverted ? -pitch : pitch;
    ropeStep.cutRequested = Pressed(read(input, kChuteAction)) ||
                            (glideReelAllowed && Pressed(read(input, kReelInAction)));
    glideInputCharacter = ropeStep.character;
    return forward;
}

const BYTE* __fastcall ReadChuteCommand(void* input, void*, unsigned action)
{
    const jc2::HandlerScope handler("ParachuteMomentumFix::ReadChuteCommand");
    const auto read = reinterpret_cast<InputAction>(image + kInputActionRva);
    const auto* chute = read(input, action);
    if (Pressed(chute) || !glideInputCharacter || !glideReelAllowed)
        return chute;

    const auto* owner = LocalPlayerOwner();
    if (!owner || owner + kCharacterInterfaceOffset != glideInputCharacter || !InParachute(owner))
        return chute;

    const auto* reel = read(input, kReelInAction);
    if (!Pressed(reel))
        return chute;

    const auto* actions = ReadField<const void*>(owner, 0x484);
    const auto* device = actions ? ReadField<const void*>(actions, 0xD0) : nullptr;
    return device && FixedPlayerWire(device, owner) ? reel : chute;
}

void MarkManualCut(const BYTE* owner)
{
    AcquireSRWLockExclusive(&ropeLock);
    if (trackedRope.owner == owner && trackedRope.wire == ropeStep.wire && trackedRope.wire)
        trackedRope.manualCut = true;
    ReleaseSRWLockExclusive(&ropeLock);
}

bool SamePoint(const Velocity& a, const Velocity& b)
{
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

void ReplayAnchorHit(const BYTE* owner)
{
    const auto sendEvent = reinterpret_cast<CharacterEvent>(image + kCharacterEventRva);
    if (auto* aimState = ReadField<BYTE*>(owner, 0xA34))
        aimState[0x2B4] = reinterpret_cast<InMovementState>(image + kWallMovementRva)(owner);
    sendEvent(owner, image + kReelUpperHookHitRva, 2);
    sendEvent(owner, image + kReelHookHitEventRva, 0);
}

void RecordReelTakeover(const TrackedRope& rope, bool reattached)
{
    AcquireSRWLockExclusive(&ropeLock);
    transferredReel = rope;
    ReleaseSRWLockExclusive(&ropeLock);
    Log(reattached ? "The native reel took over after reattaching the original world anchor.\r\n"
                   : "The native reel took over the existing parachute wire.\r\n");
}

void TraceStockReel(const BYTE* owner)
{
    thread_local const void* lastWire;
    thread_local unsigned lastState;
    const auto* actions = ReadField<const void*>(owner, 0x484);
    const auto* device = actions ? ReadField<const void*>(actions, 0xD0) : nullptr;
    const auto* wire = device ? ReadField<const void*>(device, 0x128) : nullptr;
    if (!wire || InParachute(owner))
    {
        lastWire = nullptr;
        return;
    }
    const auto state = MovementState(owner);
    if (wire != lastWire || state != lastState)
    {
        lastWire = wire;
        lastState = state;
        char line[120];
        std::snprintf(line, sizeof(line), "Stock grapple wire attached outside parachute at %lu ms (movement %08X).\r\n",
                      GetTickCount(), state);
        Log(line);
    }
}

void TryNativeReel(void* controller)
{
    const auto* owner = LocalPlayerOwner();
    if (!owner || ReadField<const void*>(controller, 0x40) != owner)
        return;
    if (LoggingEnabled())
        TraceStockReel(owner);

    const auto* actions = ReadField<const void*>(owner, 0x484);
    const auto* activeDevice = actions ? ReadField<const void*>(actions, 0xD0) : nullptr;
    const auto* activeWire = activeDevice ? ReadField<const void*>(activeDevice, 0x128) : nullptr;
    AcquireSRWLockExclusive(&ropeLock);
    auto pending = reelHandoff;
    if (transferredReel.wire != activeWire || transferredReel.owner != owner)
        transferredReel = {};
    ReleaseSRWLockExclusive(&ropeLock);
    if (!pending.rope.wire || owner != pending.rope.owner)
        return;

    const float dt = FocusedSimulationStep();
    if (dt == 0.0f)
        return;

    pending.secondsLeft -= dt;
    pending.retryInSeconds -= dt;
    AcquireSRWLockExclusive(&ropeLock);
    const bool currentRequest = reelHandoff.queuedAt == pending.queuedAt && reelHandoff.rope.wire == pending.rope.wire;
    if (currentRequest)
    {
        reelHandoff.secondsLeft = pending.secondsLeft;
        reelHandoff.retryInSeconds = pending.retryInSeconds;
    }
    ReleaseSRWLockExclusive(&ropeLock);
    if (!currentRequest || pending.retryInSeconds > 0.0f)
        return;

    auto* device = pending.rope.device;
    const bool sameDevice = activeDevice == device;
    const auto* currentWire = sameDevice ? activeWire : nullptr;
    const bool sameWire = currentWire == pending.rope.wire && FixedPlayerWire(device, owner) == currentWire;
    const bool wireCleared = sameDevice && !currentWire;
    Velocity anchor{};
    if (sameWire)
        reinterpret_cast<ReadAnchor>(image + kReadAnchorRva)(device, &anchor);
    const bool sameAnchor = sameWire && SamePoint(anchor, pending.rope.anchor);
    const bool expired = pending.secondsLeft <= 0.0f;
    const unsigned state = MovementState(owner);
    const bool ready = sameDevice && !InParachute(owner) && state != ReadField<unsigned>(image, kParachuteToFreefallStateRva);
    if ((sameAnchor || wireCleared) && !ready && !expired)
        return;

    // Clear the request before dispatching a movement event that can close the canopy again.
    AcquireSRWLockExclusive(&ropeLock);
    const bool ownsRequest = reelHandoff.queuedAt == pending.queuedAt && reelHandoff.rope.wire == pending.rope.wire;
    if (ownsRequest)
        reelHandoff = {};
    ReleaseSRWLockExclusive(&ropeLock);
    if (!ownsRequest)
        return;
    if (!sameAnchor && !wireCleared)
    {
        Log("Native reel handoff ended because a different anchor took over.\r\n");
        return;
    }

    if (sameAnchor && InNativeReel(state))
    {
        RecordReelTakeover(pending.rope, pending.reattached);
        return;
    }

    if (InParachute(owner))
        return;

    if (sameAnchor && ready && !expired && (!pending.attempted || pending.attemptedState != state))
    {
        pending.attempted = true;
        pending.attemptedState = state;
        struct RestoreReplayAnchor
        {
            const TrackedRope* previous;
            ~RestoreReplayAnchor() { replayingAnchor = previous; }
        } restore{replayingAnchor};
        replayingAnchor = &pending.rope;
        ReplayAnchorHit(owner);
        if (FixedPlayerWire(device, owner) == pending.rope.wire && InNativeReel(MovementState(owner)))
        {
            RecordReelTakeover(pending.rope, pending.reattached);
            return;
        }
    }

    bool wait = sameAnchor && !expired && FixedPlayerWire(device, owner) == pending.rope.wire;
    if (ready && !pending.reattached && (expired || !ReadField<const void*>(device, 0x128)))
    {
        if (const auto* rebuilt = ReattachForNativeReel(ToAnchor(pending.rope)))
        {
            pending.rope.wire = rebuilt;
            pending.reattached = true;
            pending.attempted = false;
            pending.secondsLeft = kReelHandoffSeconds;
            if (InNativeReel(MovementState(owner)))
            {
                RecordReelTakeover(pending.rope, true);
                return;
            }
            wait = true;
        }
    }

    if (wait)
    {
        pending.retryInSeconds = kReelRetrySeconds;
        AcquireSRWLockExclusive(&ropeLock);
        if (!reelHandoff.rope.wire)
            reelHandoff = pending;
        ReleaseSRWLockExclusive(&ropeLock);
        return;
    }

    if (FixedPlayerWire(device, owner) == pending.rope.wire && !InNativeReel(MovementState(owner)))
        reinterpret_cast<ReleaseWire>(image + kReleaseWireRva)(device);
    Log("Parachute reel handoff ended without entering a stock reel state.\r\n");
}

Velocity* CaptureRopeAnchor(void* device, Velocity* anchor)
{
    auto* result = reinterpret_cast<ReadAnchor>(image + kReadAnchorRva)(device, anchor);
    if (!ropeStep.character)
        return result;

    ropeStep.canopy = GetCanopy(ropeStep.character);
    const auto* owner = LocalPlayerOwner();
    if (!ropeStep.canopy || owner != ropeStep.character - kCharacterInterfaceOffset)
        return result;

    ropeStep.wire = FixedPlayerWire(device, owner);
    if (ropeStep.wire)
    {
        ropeStep.device = device;
        const auto position = ReadField<Velocity>(owner, 0x18C);
        ropeStep.toAnchor = {anchor->x - position.x, anchor->y - position.y, anchor->z - position.z};
        AcquireSRWLockExclusive(&ropeLock);
        const bool started = !ropeEnabled || trackedRope.wire != ropeStep.wire || trackedRope.canopy != ropeStep.canopy ||
                             !SamePoint(trackedRope.anchor, *anchor);
        if (started)
        {
            const auto* endpoint = ReadField<const void*>(ropeStep.wire, 0x24);
            trackedRope = {ropeStep.canopy, ropeStep.wire, *anchor, ReadField<Velocity>(endpoint, 0x30),
                           ReadField<unsigned>(endpoint, 0x40), {}, false, owner, device, GetTickCount64(), false, false};
        }
        ReleaseSRWLockExclusive(&ropeLock);
        if (started && LoggingEnabled())
        {
            char line[152];
            std::snprintf(line, sizeof(line), "Parachute rope engaged at %.1f m. Live wire limit %.1f m.\r\n",
                          std::hypot(ropeStep.toAnchor.x, ropeStep.toAnchor.y, ropeStep.toAnchor.z),
                          std::sqrt(ReadField<float>(device, 0x10C)));
            Log(line);
        }
    }
    return result;
}

void ApplyRopeVelocity(Velocity& command)
{
    if (!ropeStep.wire)
        return;

    RopeStep step{};
    AcquireSRWLockExclusive(&ropeLock);
    if (trackedRope.wire == ropeStep.wire && trackedRope.canopy == ropeStep.canopy)
        step = ReelRope(trackedRope.state, ropeStep.toAnchor, ropeStep.velocity, glideTimestep, ropeStep.pitch);
    ReleaseSRWLockExclusive(&ropeLock);
    if (!step.valid)
        return;

    ropeStep.applied = true;
    ropeStep.release = step.release && !ropeStep.cutRequested;
    ropeStep.apex = step.apex;
    command = {ropeStep.velocity.x + step.acceleration.x * glideTimestep,
               ropeStep.velocity.y + step.acceleration.y * glideTimestep,
               ropeStep.velocity.z + step.acceleration.z * glideTimestep};
}

bool ParachuteUsesRope(const BYTE* owner)
{
    return ropeEnabled && InParachute(owner) && ReadField<BYTE>(owner, 0x47C) &&
           GetCanopy(owner + kCharacterInterfaceOffset);
}

bool BlockReelInput(const BYTE* owner)
{
    const jc2::HandlerScope handler("ParachuteMomentumFix::BlockReelInput");
    return canopyInstalled && !nativeReelIn && InParachute(owner);
}

bool BlockReel(const BYTE* owner)
{
    const jc2::HandlerScope handler("ParachuteMomentumFix::BlockReel");
    if (!canopyInstalled)
        return false;
    if (BlockReelInput(owner))
        return true;
    const auto* actions = ReadField<const void*>(owner, 0x484);
    const auto* device = actions ? ReadField<const void*>(actions, 0xD0) : nullptr;
    return device && ParachuteUsesRope(owner) && FixedPlayerWire(device, owner);
}

/// Wire deletion callback the trace forwards to: the stock one, or another mod's hook found in the slot.
void* nextDeleteWire;

void* __fastcall TraceWireDeletion(void* wire, void*, unsigned flags)
{
    const jc2::HandlerScope handler("ParachuteMomentumFix::TraceWireDeletion");
    bool tracked = false;
    if (LoggingEnabled())
    {
        AcquireSRWLockShared(&ropeLock);
        tracked = wire == trackedRope.wire || wire == transferredReel.wire || wire == reelHandoff.rope.wire;
        ReleaseSRWLockShared(&ropeLock);
    }
    if (tracked)
    {
        void* callers[10]{};
        const USHORT count = CaptureStackBackTrace(1, ARRAYSIZE(callers), callers, nullptr);
        char line[256];
        int length = std::snprintf(line, sizeof(line), "Tracked parachute wire destroyed at %lu ms (life %.2f). Native callers:",
                                   GetTickCount(), ReadField<float>(wire, 0x10));
        const auto base = reinterpret_cast<std::uintptr_t>(image);
        for (USHORT i = 0; i < count; ++i)
        {
            const auto rva = reinterpret_cast<std::uintptr_t>(callers[i]) - base;
            if (rva < kImageSize)
                length += std::snprintf(line + length, sizeof(line) - length, " %08lX", static_cast<unsigned long>(rva));
        }
        std::snprintf(line + length, sizeof(line) - length, ".\r\n");
        Log(line);
    }

    return reinterpret_cast<DeleteWire>(nextDeleteWire)(wire, flags);
}

void CheckInactiveRope(const GlideRopeStep& step)
{
    const auto* canopy = step.canopy ? step.canopy : GetCanopy(step.character);
    if (!canopy)
        return;

    AcquireSRWLockShared(&ropeLock);
    const auto rope = trackedRope;
    ReleaseSRWLockShared(&ropeLock);
    if (rope.canopy != canopy || !rope.wire || LocalPlayerOwner() != rope.owner)
        return;

    const auto* actions = ReadField<const void*>(rope.owner, 0x484);
    const auto* device = actions ? ReadField<const void*>(actions, 0xD0) : nullptr;
    const auto* wire = device == rope.device ? ReadField<const void*>(device, 0x128) : nullptr;
    // JC2 can skip its pull for input handling while the same wire is still attached.
    if (wire == rope.wire && FixedPlayerWire(device, rope.owner) == wire)
        return;

    if (!TakeRope(canopy).wire || !LoggingEnabled())
        return;

    const auto pos = ReadField<Velocity>(rope.owner, 0x18C);
    const float distance = std::hypot(rope.anchor.x - pos.x, rope.anchor.y - pos.y, rope.anchor.z - pos.z);
    const char* status = "cleared";
    if (wire == rope.wire)
        status = ReadField<float>(wire, 0x10) > 0.0f ? "changed endpoints or state" : "expired";
    else if (wire)
        status = "replaced";
    char line[185];
    std::snprintf(line, sizeof(line), "Native parachute wire %s after %llu ms at %.1f m from the anchor (rope length %.1f m).\r\n",
                  status, GetTickCount64() - rope.startedAt, distance, rope.state.length);
    Log(line);
}

void FinishRopeStep(void* character, const Velocity& command)
{
    if (ropeStep.character != character)
        return;
    const auto step = ropeStep;
    ropeStep = {};
    if (!step.applied)
    {
        CheckInactiveRope(step);
        return;
    }

    if (mode == Mode::GlideCarry)
    {
        const auto* physics = ReadField<const void*>(character, kPhysicsCharacterOffset);
        auto* context = physics ? ReadField<void*>(physics, kHavokContextOffset) : nullptr;
        const auto now = LoggingEnabled() ? GetTickCount64() : 0;
        AcquireSRWLockExclusive(&physicsTraceLock);
        if (context)
        {
            if (physicsTrace.canopy != step.canopy || physicsTrace.context != context)
                physicsTrace = {context, physicsTrace.launchId + 1, now, now, 0, command, true, false, step.canopy};
            handoff.character = character;
            handoff.launchId = physicsTrace.launchId;
        }
        ReleaseSRWLockExclusive(&physicsTraceLock);
    }

    if (!step.release)
        return;

    const auto* owner = LocalPlayerOwner();
    if (owner != step.character - kCharacterInterfaceOffset || GetCanopy(step.character) != step.canopy ||
        FixedPlayerWire(step.device, owner) != step.wire)
    {
        return;
    }

    reinterpret_cast<ReleaseWire>(image + kReleaseWireRva)(step.device);
    AcquireSRWLockExclusive(&ropeLock);
    if (trackedRope.wire == step.wire && trackedRope.canopy == step.canopy)
        trackedRope = {};
    ReleaseSRWLockExclusive(&ropeLock);
    if (LoggingEnabled())
    {
        char line[152];
        std::snprintf(line, sizeof(line), "Parachute rope %s release at %.1f m with %.1f m/s horizontal and %.1f m/s vertical speed.\r\n",
                      step.apex ? "apex" : "proximity", std::hypot(step.toAnchor.x, step.toAnchor.y, step.toAnchor.z),
                      HorizontalSpeed(command), command.y);
        Log(line);
    }
}

void LimitFreeGlide(const void* character, Velocity& command)
{
    if (ropeStep.character != character)
        return;

    const auto* owner = LocalPlayerOwner();
    if (!owner || owner + kCharacterInterfaceOffset != character)
        return;

    const auto* canopy = GetCanopy(ropeStep.character);
    if (!canopy || !InParachute(owner))
        return;

    const auto* actions = ReadField<const void*>(owner, 0x484);
    const auto* device = actions ? ReadField<const void*>(actions, 0xD0) : nullptr;
    const bool underPull = device && LivePlayerWire(device, owner);
    const auto position = ReadField<Velocity>(owner, 0x18C);
    AcquireSRWLockExclusive(&glideEnergyLock);
    if (energyCanopy != canopy)
    {
        energyCanopy = canopy;
        glideEnergy = {};
    }
    BalanceGlide(glideEnergy, position.y, ropeStep.velocity, command, glideTimestep, underPull);
    ReleaseSRWLockExclusive(&glideEnergyLock);
}

float SubmitGlideVelocity(void* character, Velocity velocity, float brakeLimit)
{
    Velocity balanced = velocity;
    if (ropeEnabled && ropeStep.character == character)
    {
        ApplyRopeVelocity(balanced);
        if (BalancedGlideActive())
            LimitFreeGlide(character, balanced);
    }
    if (brakeLimit >= 0.0f)
        AirBrake(balanced, glideTimestep, brakeLimit);
    if (balanced.x != velocity.x || balanced.y != velocity.y || balanced.z != velocity.z)
        reinterpret_cast<WriteVelocity>(image + kWriteVelocityRva)(character, &balanced);
    if (ropeEnabled)
        FinishRopeStep(character, balanced);
    const float output = HorizontalSpeed(balanced);
    if (handoff.character != character || (!handoff.traceActive && mode != Mode::GlideCarry))
        return output;

    const ULONGLONG commandAt = LoggingEnabled() ? GetTickCount64() : 0;
    AcquireSRWLockExclusive(&physicsTraceLock);
    if (physicsTrace.launchId == handoff.launchId)
    {
        physicsTrace.commandAt = commandAt;
        physicsTrace.command = balanced;
        physicsTrace.commandPending = true;
        physicsTrace.braking = brakeLimit >= 0.0f;
    }
    ReleaseSRWLockExclusive(&physicsTraceLock);
    if (!handoff.traceActive)
        return output;

    if (handoff.traceSample)
    {
        handoff.traceSample = false;
        handoff.nextTraceMs = handoff.traceElapsedMs + kTraceIntervalMs;
        char line[256];
        std::snprintf(line, sizeof(line),
                      "Glide +%llu ms (step %.3f ms): previous output %.2f, physics input %.2f, "
                      "after force integration %.2f, after constraints %.2f, vertical output %.2f.\r\n",
                      handoff.traceElapsedMs, glideTimestep * 1000.0, handoff.previousOutput,
                      handoff.traceInput, handoff.traceIntegrated, output, balanced.y);
        Log(line);
    }
    handoff.previousOutput = output;
    return output;
}


void AttachWireTrace()
{
    if (wireTraceAttempted || !canopyInstalled || !LoggingEnabled())
        return;
    wireTraceAttempted = true;
    nextDeleteWire = ReadField<void*>(image, kWireVtableRva);
    if (nextDeleteWire != image + kDeleteWireRva)
        Log("Native wire deletion slot already holds another mod's hook. Chained to it.\r\n");
    if (!SwapSlot(kWireVtableRva, reinterpret_cast<void*>(&TraceWireDeletion), nextDeleteWire))
        Log("Native wire deletion diagnostics could not attach.\r\n");
}

/// Applies saved settings after a Mods menu save.
/// <remarks>
/// Controller thread only. Logging and Air Brake Cut Speed apply at once. The rest wait until the local player
/// is out of the canopy with no tracked rope, so a glide or swing never changes rules midway.
/// </remarks>
void RefreshSettings()
{
    if (liveSettings.Changed())
    {
        wchar_t path[MAX_PATH];
        if (SettingsPath(path))
        {
            pendingSettings = ReadSettings(path);
            settingsPending = !(pendingSettings == appliedSettings);
            logFile.Enable(pendingSettings.logging);
            airBrakeCutSpeed = pendingSettings.airBrakeCutSpeed;
            appliedSettings.logging = pendingSettings.logging;
            appliedSettings.airBrakeCutSpeed = pendingSettings.airBrakeCutSpeed;
        }
    }
    AttachWireTrace();
    if (!settingsPending)
        return;

    const auto player = FindLocalPlayer();
    if (!player.owner || InParachute(player.owner))
        return;
    AcquireSRWLockShared(&ropeLock);
    const bool roped = trackedRope.wire || reelHandoff.rope.wire || transferredReel.wire;
    ReleaseSRWLockShared(&ropeLock);
    if (roped)
        return;

    settingsPending = false;
    AcquireSRWLockExclusive(&glideEnergyLock);
    energyCanopy = nullptr;
    glideEnergy = {};
    ReleaseSRWLockExclusive(&glideEnergyLock);
    StoreSettings(pendingSettings);
    LogSettings("Applied saved settings", pendingSettings);
}

void UpdateParachute(void* controller, bool sharedReady)
{
    const jc2::HandlerScope handler("ParachuteMomentumFix::UpdateParachute");
    if (!canopyAttempted)
    {
        canopyAttempted = true;
        controllerThread.store(GetCurrentThreadId());
        const NativeSlot tracked[]{
            {kCanopyLaunchSlotRva, reinterpret_cast<void*>(&UpdateCanopyLaunch), &nextLaunch},
            {kCanopyCloseSlotRva, reinterpret_cast<void*>(&CloseTrackedCanopy), &nextClose},
            {kCanopyCloseSlotRva + sizeof(void*), reinterpret_cast<void*>(&CloseTrackedCanopyNow), &nextCloseNow},
        };
        canopyInstalled = sharedReady && InstallSlots(tracked);
        Log(canopyInstalled ? "Parachute callbacks attached on the native player controller thread.\r\n" :
                             "Parachute callbacks were unavailable.\r\n");
    }
    RefreshSettings();
    SyncFineAim();
    SyncSkinThrusters();
    if (canopyInstalled && nativeReelIn)
        TryNativeReel(controller);
}

}

extern "C" __declspec(dllexport) bool __cdecl JC2ParachuteKeepsGrapplePivot(const void* owner, const void* device,
                                                                          const void* wire)
{
    if (!owner || !device || !wire || !canopyInstalled || !ropeEnabled || GetCurrentThreadId() != controllerThread.load())
        return false;

    const auto player = FindLocalPlayer();
    return player.owner == owner && player.device == device && ParachuteUsesRope(player.owner) &&
           FixedPlayerWire(device, player.owner) == wire;
}

extern "C" __declspec(dllexport) const FlightHooksV1* __cdecl JC2GetFlightHooksV1()
{
    if (!hooksReady.load())
        return nullptr;
    static const FlightHooksV1 hooks{reinterpret_cast<const void*>(&DispatchAim), nullptr, &UpdateParachute,
        nullptr, nullptr,
        &UpdateCanopyGlide, nullptr, nullptr, &BlockReelInput, &BlockReel};
    return &hooks;
}
extern "C" __declspec(dllexport) void __cdecl InitializeASI()
{
    if (InterlockedExchange(&initialized, 1) != 0)
        return;

    LoadSettings();
    image = reinterpret_cast<const BYTE*>(GetModuleHandleW(nullptr));
    if (!image)
        return;

    Log("JC2 Parachute Improvements " JC2_FIX_VERSION " waiting for the native player controller.\r\n");
    Log(RegisterPhysics() ? "Canopy carry registered on the four Havok Update sites.\r\n" :
                            "Could not register the canopy carry. It needs Asset Composition 0.20.0 or later.\r\n");
    hooksReady.store(true);
    WatchForLocalPlayer();
}
