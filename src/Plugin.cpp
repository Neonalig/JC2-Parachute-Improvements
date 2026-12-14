#include "Momentum.h"
#include "Rope.h"
#include "GlideEnergy.h"
#include "WingsuitRuntime.h"

#include <Windows.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <cwctype>
#include <intrin.h>

namespace
{
constexpr DWORD kImageTimestamp = 0x4C1B5791;
constexpr DWORD kImageSize = 0x10D2000;
constexpr DWORD kReadVelocityRva = 0x4A0BD0;
constexpr DWORD kWriteVelocityRva = 0x467FA0;
constexpr DWORD kReadTimestepRva = 0x0D3690;
constexpr DWORD kPhysicsCharacterOffset = 0x140;
constexpr DWORD kHavokContextOffset = 0x84;
constexpr DWORD kCharacterInterfaceOffset = 0xF0;
constexpr ULONGLONG kHandoffWindowMs = 100;
constexpr ULONGLONG kTraceWindowMs = 1500;
constexpr ULONGLONG kTraceIntervalMs = 100;
constexpr DWORD kAnimatedParachuteVtableRva = 0xAB4224;
constexpr DWORD kCanopyCloseSlotRva = kAnimatedParachuteVtableRva + 0x1C;
constexpr DWORD kCanopyCloseRva = 0x1A7230;
constexpr DWORD kCanopyCloseNowRva = 0x349000;
constexpr DWORD kCanopyGlideSlotRva = 0xAC24C4;
constexpr DWORD kCanopyGlideRva = 0x1A9950;
constexpr DWORD kSkyDiveUpdateSlotRva = 0xAC2C38;
constexpr DWORD kSkyDiveUpdateRva = 0x219510;
constexpr DWORD kFreefallCameraSlotRva = 0xAB8234;
constexpr DWORD kFreefallCameraRva = 0x252160;
constexpr DWORD kSubmitAirPoseRva = 0x4812B0;
constexpr DWORD kCanopyLaunchSlotRva = 0xAC2FF4;
constexpr DWORD kCanopyLaunchRva = 0x1819E0;
constexpr DWORD kReadAnchorRva = 0x278000;
constexpr DWORD kReleaseWireRva = 0x3504B0;
constexpr DWORD kReelAvailableSlotRva = 0xAC7844;
constexpr DWORD kReelAvailableRva = 0x1C2DF0;
constexpr DWORD kPlayerAimSlotRva = 0xA4CD68;
constexpr DWORD kPlayerAimRva = 0x1DF870;
constexpr DWORD kParachuteExitCallerRva = 0x23A7D4;
constexpr DWORD kParachuteMovementRva = 0x36FC30;
constexpr DWORD kCharacterEventRva = 0x33F7F0;
constexpr DWORD kReelHookHitEventRva = 0xD96B7C;
constexpr DWORD kReelUpperHookHitRva = 0xD968A8;
constexpr DWORD kStateTokenRva = 0x3F5240;
constexpr DWORD kReelStartStateRva = 0xD96A5C;
constexpr DWORD kReelFlightStateRva = 0xD967C4;
constexpr DWORD kReelToStuntStateRva = 0xD96660;
constexpr DWORD kStuntReelFlightStateRva = 0xD96F38;
constexpr DWORD kParachuteToFreefallStateRva = 0xD96DCC;
constexpr DWORD kAttachWorldAnchorRva = 0x138470;
constexpr DWORD kDeleteWireRva = 0x16B250;
constexpr DWORD kInputActionRva = 0x584140;
constexpr DWORD kInputAmountRva = 0x380730;
constexpr DWORD kInputSettingsSlotRva = 0xD96074;
constexpr DWORD kUiManagerSlotRva = 0xD8FC20;
constexpr DWORD kAssignStringSlotRva = 0x993264;
constexpr DWORD kGameClockSlotRva = 0xD8FD24;
constexpr unsigned kMoveForwardAction = 0x1E;
constexpr unsigned kMoveBackwardAction = 0x1F;
constexpr unsigned kMoveLeftAction = 0x20;
constexpr unsigned kMoveRightAction = 0x21;
constexpr unsigned kChuteAction = 0x47;
constexpr unsigned kReelInAction = 0x52;
constexpr unsigned kDeployKey = 4;
constexpr unsigned kBrakeKey = 53;
constexpr unsigned kBoostKey = 51;
constexpr unsigned kGrappleKey = 110;
constexpr BYTE kPressed = 2;
constexpr DWORD kWallMovementRva = 0x3EBC20;
constexpr float kReelHandoffSeconds = 0.9f;
constexpr float kReelRetrySeconds = 0.04f;
constexpr DWORD kPlayerManagerSlotRva = 0xD8FB24;
constexpr DWORD kPlayerVtableRva = 0xAB881C;
constexpr DWORD kDeviceVtableRva = 0xABA968;
constexpr DWORD kWireVtableRva = 0xABA9C8;
constexpr std::uintptr_t kEndpointSize = 0x5C;

using ReadVelocity = Velocity*(__thiscall*)(void*, Velocity*);
using WriteVelocity = void(__thiscall*)(void*, const Velocity*);
using ReadTimestep = float(__thiscall*)(void*, bool);
using HavokStep = void(__thiscall*)(void*, void*, BYTE*, Velocity*);
using CloseCanopy = void(__thiscall*)(void*);
using CanopyGlide = void(__thiscall*)(void*, const void*, void*);
using FreefallCamera = void(__thiscall*)(void*, void*);
std::atomic<FreefallCamera> nextFreefallCamera{};
using CanopyLaunch = void(__thiscall*)(void*, const void*);
using ReadAnchor = Velocity*(__thiscall*)(void*, Velocity*);
using ReleaseWire = void(__thiscall*)(void*);
using ReelAvailable = bool(__thiscall*)(void*, const BYTE*);
using PlayerAim = void(__thiscall*)(void*);
using InMovementState = bool(__thiscall*)(const void*);
using CharacterEvent = bool(__thiscall*)(const void*, const void*, unsigned);
using StateToken = const unsigned*(__thiscall*)(const void*, unsigned);
using AttachWorldAnchor = void(__thiscall*)(void*, const Velocity*, const Velocity*, unsigned,
                                            const void*, const void*, const void*, const void*);
using DeleteWire = void*(__thiscall*)(void*, unsigned);
using InputAction = const BYTE*(__thiscall*)(void*, unsigned);
using InputAmount = float(__thiscall*)(const void*);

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
const BYTE* image;
HANDLE logFile = INVALID_HANDLE_VALUE;
volatile LONG initialized;
Mode mode = Mode::GlideCarry;
bool loggingEnabled;
bool ropeEnabled;
bool nativeReelIn;
bool balancedGlideRequested;
volatile LONG reelGuardAttempted;
SRWLOCK playerAimSlotLock = SRWLOCK_INIT;
std::atomic<PlayerAim> nextPlayerAim{};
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
bool wingsuitRequested = true;
std::atomic<bool> wingsuitInstalled{};
std::atomic<PlayerAim> nextWingsuitAim{};
wingsuit::Tuning wingsuitTuning;
float wingsuitCameraDistance = 1.7f;
wingsuit::Booster wingsuitBooster;
wingsuit::Session wingsuitSession;
SRWLOCK wingsuitLock = SRWLOCK_INIT;
std::atomic<void*> wingsuitInput{};
std::atomic<void*> wingsuitEligibleInput{};
std::atomic<const BYTE*> wingsuitCutOwner{};
std::atomic<const void*> wingsuitObservedContext{};
std::atomic<DWORD> wingsuitControllerThread{};
std::uint64_t wingsuitEpoch{};
LONG wingsuitGameplayHooksAttempted;
LONG wingsuitPoseAttempted;
using CheckCondition = bool(__thiscall*)(const void*, const void*);
CheckCondition nextWingRayFan;
CheckCondition nextWingForwardFan;
CheckCondition nextWingAboveWater;

void InstallWingsuitPose();
void ApplyWingsuitPose(const BYTE* owner);
void InstallWingsuitGameplayHooks();
bool InstallCharacterPhysics();
bool Install();
void* WingsuitControls(const BYTE* owner);
bool InParachute(const BYTE* owner);
bool ReelInputAllowed(void* input);
const BYTE* __fastcall ReadRopePitch(void* input, void*, unsigned action);
const BYTE* __fastcall ReadChuteCommand(void* input, void*, unsigned action);
void MarkManualCut(const BYTE* owner);
const BYTE* FixedPlayerWire(const void* device, const BYTE* owner);
Velocity* CaptureRopeAnchor(void* device, Velocity* anchor);
void SubmitGlideVelocity(void* character, const Velocity* velocity);
const BYTE* ReattachForNativeReel(const TrackedRope& rope);

struct LocalPlayer
{
    const BYTE* owner;
    const void* device;
};

LocalPlayer FindLocalPlayer();

void Log(const char* line)
{
    if (!loggingEnabled)
        return;

    if (logFile == INVALID_HANDLE_VALUE)
    {
        OutputDebugStringA(line);
        return;
    }

    DWORD written;
    WriteFile(logFile, line, static_cast<DWORD>(std::strlen(line)), &written, nullptr);
}

bool BalancedGlideActive()
{
    return ropeEnabled && balancedGlideRequested;
}

float WingsuitSetting(const wchar_t* path, const wchar_t* section, const wchar_t* name,
                      float fallback, float minimum, float maximum)
{
    wchar_t value[48]{};
    const auto length = GetPrivateProfileStringW(section, name, L"", value, ARRAYSIZE(value), path);
    if (!length || length >= ARRAYSIZE(value) - 1)
        return fallback;
    wchar_t* end{};
    const float number = std::wcstof(value, &end);
    if (end == value || !std::isfinite(number))
        return fallback;
    while (std::iswspace(*end))
        ++end;
    return *end ? fallback : std::clamp(number, minimum, maximum);
}

void LoadWingsuitSettings(const wchar_t* path)
{
    constexpr auto flight = L"Wingsuit";
    constexpr auto boost = L"WingsuitBooster";
    wingsuitRequested = GetPrivateProfileIntW(flight, L"Enabled", 1, path) == 1;
    wingsuitBooster.enabled = GetPrivateProfileIntW(boost, L"Enabled", 0, path) == 1;
    auto& t = wingsuitTuning;
    t.glideRatio = WingsuitSetting(path, flight, L"GlideRatio", t.glideRatio, 1.0f, 12.0f);
    t.stallSpeed = WingsuitSetting(path, flight, L"StallSpeed", t.stallSpeed, 5.0f, 35.0f);
    t.maxSpeed = WingsuitSetting(path, flight, L"MaxSpeed", t.maxSpeed, 45.0f, 105.0f);
    t.turnRate = WingsuitSetting(path, flight, L"TurnRate", t.turnRate, 30.0f, 210.0f);
    t.pitchRate = WingsuitSetting(path, flight, L"PitchRate", t.pitchRate, 30.0f, 180.0f);
    t.maxDive = WingsuitSetting(path, flight, L"DiveAngle", t.maxDive, 35.0f, 85.0f);
    t.maxClimb = WingsuitSetting(path, flight, L"ClimbAngle", t.maxClimb, 10.0f, 50.0f);
    t.airBrake = WingsuitSetting(path, flight, L"AirBrake", t.airBrake, 0.5f, 6.0f);
    t.impactDamage = WingsuitSetting(path, flight, L"ImpactDamage", t.impactDamage, 0.0f, 3.0f);
    wingsuitCameraDistance = WingsuitSetting(path, flight, L"CameraDistanceScale", wingsuitCameraDistance, 1.0f, 2.8f);
    auto& b = wingsuitBooster;
    b.acceleration = WingsuitSetting(path, boost, L"Acceleration", b.acceleration, 5.0f, 60.0f);
    b.maxSpeed = std::max(t.maxSpeed, WingsuitSetting(path, boost, L"MaxSpeed", b.maxSpeed, t.maxSpeed, 115.0f));
    b.duration = WingsuitSetting(path, boost, L"Duration", b.duration, 0.5f, 30.0f);
    b.recharge = WingsuitSetting(path, boost, L"Recharge", b.recharge, 1.0f, 60.0f);
}

void LoadSettings()
{
    wchar_t path[MAX_PATH];
    const DWORD length = GetModuleFileNameW(nullptr, path, ARRAYSIZE(path));
    if (length == 0 || length >= ARRAYSIZE(path))
        return;

    wchar_t* separator = std::wcsrchr(path, L'\\');
    if (!separator)
        return;

    wchar_t* filename = separator + 1;
    const size_t capacity = ARRAYSIZE(path) - (filename - path);
    if (wcscpy_s(filename, capacity, L"JC2ParachuteMomentumFix.ini") != 0)
        return;

    loggingEnabled = GetPrivateProfileIntW(L"Momentum", L"Logging", 0, path) == 1;
    ropeEnabled = GetPrivateProfileIntW(L"Momentum", L"RopeGrapple", 0, path) == 1;
    nativeReelIn = GetPrivateProfileIntW(L"Momentum", L"NativeReelIn", 0, path) == 1;
    balancedGlideRequested = GetPrivateProfileIntW(L"Momentum", L"BalancedGlide", 1, path) == 1;

    LoadWingsuitSettings(path);
    wchar_t value[32];
    GetPrivateProfileStringW(L"Momentum", L"Mode", L"GlideCarry", value, ARRAYSIZE(value), path);
    if (loggingEnabled && wcscpy_s(filename, capacity, L"JC2ParachuteMomentumFix.log") == 0)
    {
        logFile = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    }

    if (_wcsicmp(value, L"Native") == 0)
    {
        mode = Mode::Native;
        Log("Momentum mode: Native.\r\n");
    }
    else if (_wcsicmp(value, L"PreRelease") == 0)
    {
        mode = Mode::PreRelease;
        Log("Momentum mode: PreRelease.\r\n");
    }
    else if (_wcsicmp(value, L"Threshold") == 0)
    {
        mode = Mode::Threshold;
        Log("Momentum mode: Threshold.\r\n");
    }
    else
    {
        if (_wcsicmp(value, L"GlideCarry") != 0)
            Log("Unrecognized momentum mode. Using GlideCarry.\r\n");
        Log("Momentum mode: GlideCarry.\r\n");
    }
}

template <typename Type>
Type ReadField(const void* object, size_t offset)
{
    Type value;
    std::memcpy(&value, static_cast<const BYTE*>(object) + offset, sizeof(value));
    return value;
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
    const auto rope = ropeEnabled ? TakeRope(canopy) : TrackedRope{};
    const auto callerRva = reinterpret_cast<std::uintptr_t>(caller) - reinterpret_cast<std::uintptr_t>(image);
    if (nativeReelIn && rope.wire && rope.manualCut && callerRva == kParachuteExitCallerRva && nextPlayerAim.load())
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
    if (loggingEnabled && (rope.wire || carryWasActive))
    {
        char line[136];
        std::snprintf(line, sizeof(line), "Native canopy %s at %lu ms (caller RVA %08lX, rope active %u, manual cut %u).\r\n",
                      event, GetTickCount(), static_cast<unsigned long>(callerRva),
                      static_cast<unsigned>(rope.wire != nullptr), static_cast<unsigned>(rope.manualCut));
        Log(line);
    }
}

void __fastcall CloseTrackedCanopy(void* canopy)
{
    EndGlide(canopy, "close", _ReturnAddress());
    reinterpret_cast<CloseCanopy>(image + kCanopyCloseRva)(canopy);
}

void __fastcall CloseTrackedCanopyNow(void* canopy)
{
    EndGlide(canopy, "immediate close", _ReturnAddress());
    reinterpret_cast<CloseCanopy>(image + kCanopyCloseNowRva)(canopy);
}

bool CarryCanopyVelocity(void* context, BYTE* input, Velocity& requested)
{
    if (mode != Mode::GlideCarry || ReadField<unsigned>(context, 0x10) != wingsuit::kFlyingState ||
        !ReadField<BYTE>(input, 0x40))
        return false;

    AcquireSRWLockExclusive(&physicsTraceLock);
    const auto trace = physicsTrace;
    if (trace.context == context)
        physicsTrace.commandPending = false;
    ReleaseSRWLockExclusive(&physicsTraceLock);
    if (trace.context != context || !trace.canopy || trace.commandPending)
        return false;
    requested = ReadField<Velocity>(input, 0x10);
    auto command = requested;
    if (!KeepIncomingGlide(command, ReadField<Velocity>(input, 0xA0)))
        return false;
    std::memcpy(input + 0x10, &command, sizeof(command));
    return true;
}

bool AdjustLaunchVelocity(void* character, Velocity& velocity)
{
    if (handoff.character != character || !handoff.pendingSample)
        return false;

    handoff.pendingSample = false;
    const float afterDetach = loggingEnabled ? HorizontalSpeed(velocity) : 0.0f;
    bool replaced = false;
    if (mode == Mode::PreRelease)
        replaced = UseHorizontalSample(velocity, handoff.beforeDetach);
    else if (mode == Mode::Threshold)
        replaced = RestoreHorizontal(velocity, handoff.beforeDetach);
    if (!loggingEnabled)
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
    handoff.submittedAt = loggingEnabled || mode == Mode::Threshold ? GetTickCount64() : 0;
    handoff.pendingGlide = loggingEnabled || mode == Mode::Threshold;
    handoff.traceActive = loggingEnabled;
    handoff.traceSample = false;
    handoff.nextTraceMs = 0;
    handoff.previousOutput = loggingEnabled ? HorizontalSpeed(velocity) : 0.0f;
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
    const auto native = reinterpret_cast<CanopyLaunch>(image + kCanopyLaunchRva);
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
    handoff.pendingSample = loggingEnabled || mode == Mode::PreRelease || mode == Mode::Threshold;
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
    if (ropeEnabled || (loggingEnabled && handoff.traceActive))
        glideTimestep = timestep;
}

void InstallReelGuard(const BYTE* character, bool activeWingsuit = false);

void ReadFirstGlideVelocity(void* character, Velocity* velocity)
{
    reinterpret_cast<ReadVelocity>(image + kReadVelocityRva)(character, velocity);
    if (ropeEnabled)
    {
        ropeStep.character = static_cast<const BYTE*>(character);
        ropeStep.velocity = *velocity;
        if (nativeReelIn)
            InstallReelGuard(ropeStep.character);
    }
    handoff.traceSample = false;
    if (handoff.character == character && handoff.traceActive)
    {
        handoff.traceElapsedMs = GetTickCount64() - handoff.submittedAt;
        handoff.traceActive = handoff.traceElapsedMs <= kTraceWindowMs;
        if (loggingEnabled && handoff.traceActive && handoff.traceElapsedMs >= handoff.nextTraceMs)
        {
            handoff.traceSample = true;
            handoff.traceInput = HorizontalSpeed(*velocity);
        }
    }

    if (handoff.character == character && handoff.pendingGlide)
    {
        handoff.pendingGlide = false;
        const ULONGLONG elapsed = GetTickCount64() - handoff.submittedAt;
        const float native = loggingEnabled ? HorizontalSpeed(*velocity) : 0.0f;
        const bool restored = mode == Mode::Threshold && elapsed <= kHandoffWindowMs &&
                              RestoreHorizontal(*velocity, handoff.submitted);
        if (restored)
            reinterpret_cast<WriteVelocity>(image + kWriteVelocityRva)(character, velocity);
        if (!loggingEnabled)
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

class OverrideActionPhase
{
    BYTE* state{};
    BYTE previous{};
    BYTE applied{};
public:
    OverrideActionPhase(void* input, unsigned action, BYTE phase, bool active)
    {
        if (!input || !active)
            return;
        const auto read = reinterpret_cast<InputAction>(image + kInputActionRva);
        auto* binding = const_cast<BYTE*>(read(input, action));
        if (!binding || binding == read(input, 0xFFFF))
            return;
        MEMORY_BASIC_INFORMATION page{};
        if (!VirtualQuery(binding + 3, &page, sizeof(page)) || page.State != MEM_COMMIT ||
            (page.Protect != PAGE_READWRITE && page.Protect != PAGE_WRITECOPY))
            return;
        state = binding + 3;
        previous = *state;
        applied = static_cast<BYTE>((previous & ~7) | (phase & 7));
        *state = applied;
    }

    bool Applied() const { return state != nullptr; }

    ~OverrideActionPhase()
    {
        if (state && *state == applied)
            *state = previous;
    }
};

void __fastcall UpdateCanopyGlide(void* glide, void*, const void* playerRef, void* input)
{
    const auto native = reinterpret_cast<CanopyGlide>(image + kCanopyGlideRva);
    const auto player = FindLocalPlayer();
    const auto* character = playerRef ? ReadField<const BYTE*>(playerRef, 0) : nullptr;
    if (!player.owner || character != player.owner + kCharacterInterfaceOffset)
    {
        native(glide, playerRef, input);
        return;
    }

    BeginGlideStep();
    auto* controlled = const_cast<BYTE*>(character);
    Velocity original{};
    ReadFirstGlideVelocity(controlled, &original);
    auto* actions = ropeEnabled || !nativeReelIn ? WingsuitControls(player.owner) : nullptr;
    const bool allowReel = ReelInputAllowed(actions);
    const auto read = reinterpret_cast<InputAction>(image + kInputActionRva);
    if (ropeEnabled && actions)
        ReadRopePitch(actions, nullptr, kMoveForwardAction);

    auto* device = const_cast<void*>(player.device);
    Velocity anchor{};
    if (ropeEnabled && actions && device && FixedPlayerWire(device, player.owner))
        CaptureRopeAnchor(device, &anchor);
    const auto* cut = ropeEnabled && actions ? ReadChuteCommand(actions, nullptr, kChuteAction) : nullptr;
    const bool manual = cut && (ReadField<BYTE>(cut, 3) & 7) == kPressed;
    if (manual)
        MarkManualCut(player.owner);

    auto* requestedOwner = player.owner;
    const bool wingsuitCut = input && InParachute(player.owner) &&
        wingsuitCutOwner.compare_exchange_strong(requestedOwner, nullptr);
    {
        const bool ropeCut = manual && cut != read(actions, kChuteAction);
        const OverrideActionPhase chute(input, kChuteAction, kPressed, wingsuitCut || ropeCut);
        const OverrideActionPhase reel(input, kReelInAction, 0, !allowReel);
        if (wingsuitCut)
            Log(chute.Applied() ? "Wingsuit sent the parachute command through the native glide input.\r\n"
                                : "Wingsuit could not access the native glide parachute action.\r\n");
        native(glide, playerRef, input);
    }
    if (FindLocalPlayer().owner == player.owner && GetCanopy(character))
    {
        if (!manual && ropeStep.wire && !ReadField<const void*>(device, 0x128))
        {
            AcquireSRWLockShared(&ropeLock);
            const auto rope = trackedRope;
            ReleaseSRWLockShared(&ropeLock);
            if (rope.device == device && rope.wire == ropeStep.wire && rope.state.length > 0.0f)
            {
                if (const auto* rebuilt = ReattachForNativeReel(rope))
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
        SubmitGlideVelocity(controlled, &velocity);
    }
    glideInputCharacter = nullptr;
    ropeStep = {};
}

const BYTE* LocalPlayerOwner()
{
    const auto* manager = ReadField<const void*>(image, kPlayerManagerSlotRva);
    const auto* player = manager ? ReadField<const void*>(manager, 0x3570) : nullptr;
    const auto* owner = player ? ReadField<const BYTE*>(player, 0x48) : nullptr;
    return owner && ReadField<const BYTE*>(owner, 0) == image + kPlayerVtableRva &&
                   ReadField<float>(owner, 0xE8) > 0.0f ? owner : nullptr;
}

const BYTE* LivePlayerWire(const void* device, const BYTE* owner)
{
    const auto* actions = ReadField<const void*>(owner, 0x484);
    if (!actions || ReadField<const void*>(actions, 0xD0) != device ||
        ReadField<const BYTE*>(device, 0) != image + kDeviceVtableRva ||
        ReadField<const void*>(device, 0x1F4) != owner)
    {
        return nullptr;
    }

    const auto* wire = ReadField<const BYTE*>(device, 0x128);
    if (!wire || ReadField<const BYTE*>(wire, 0) != image + kWireVtableRva ||
        !(ReadField<float>(wire, 0x10) > 0.0f))
    {
        return nullptr;
    }

    const auto begin = ReadField<std::uintptr_t>(wire, 0x24);
    const auto end = ReadField<std::uintptr_t>(wire, 0x28);
    if (!begin || end <= begin || end - begin != 2 * kEndpointSize)
        return nullptr;

    return wire;
}

const BYTE* FixedPlayerWire(const void* device, const BYTE* owner)
{
    const auto* wire = LivePlayerWire(device, owner);
    if (!wire || ReadField<BYTE>(device, 0x2AD))
        return nullptr;

    const auto* anchor = ReadField<const void*>(wire, 0x24);
    return !ReadField<const void*>(anchor, 0) && !ReadField<const void*>(anchor, 0x24) &&
                   !ReadField<const void*>(anchor, 0x58) ? wire : nullptr;
}

bool InParachute(const BYTE* owner)
{
    return owner && ReadField<const void*>(owner, 0x48C) &&
           reinterpret_cast<InMovementState>(image + kParachuteMovementRva)(owner);
}

bool Pressed(const BYTE* action)
{
    return action && (ReadField<BYTE>(action, 3) & 7) == kPressed;
}

const BYTE* __fastcall ReadRopePitch(void* input, void*, unsigned action)
{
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
                            (ReelInputAllowed(input) && Pressed(read(input, kReelInAction)));
    glideInputCharacter = ropeStep.character;
    return forward;
}

const BYTE* __fastcall ReadChuteCommand(void* input, void*, unsigned action)
{
    const auto read = reinterpret_cast<InputAction>(image + kInputActionRva);
    const auto* chute = read(input, action);
    if (Pressed(chute) || !glideInputCharacter || !ReelInputAllowed(input))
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

unsigned MovementState(const BYTE* owner)
{
    return *reinterpret_cast<StateToken>(image + kStateTokenRva)(owner, 0);
}

bool InNativeReel(unsigned state)
{
    return state == ReadField<unsigned>(image, kReelStartStateRva) ||
           state == ReadField<unsigned>(image, kReelFlightStateRva) ||
           state == ReadField<unsigned>(image, kReelToStuntStateRva);
}

void MarkManualCut(const BYTE* owner)
{
    AcquireSRWLockExclusive(&ropeLock);
    if (trackedRope.owner == owner && trackedRope.wire && trackedRope.state.length > 0.0f)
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

const BYTE* ReattachForNativeReel(const TrackedRope& rope)
{
    const auto* current = ReadField<const void*>(rope.device, 0x128);
    if (current && current != rope.wire)
        return nullptr;

    const auto normalLength = std::hypot(rope.normal.x, rope.normal.y, rope.normal.z);
    const auto position = ReadField<Velocity>(rope.owner, 0x18C);
    const float range = std::sqrt(ReadField<float>(rope.device, 0x10C));
    const float distance = std::hypot(rope.anchor.x - position.x, rope.anchor.y - position.y,
                                      rope.anchor.z - position.z);
    const bool canReattach = normalLength > 0.5f && normalLength < 1.5f && distance >= 1.0f && distance < range;
    if (!canReattach || InNativeReel(MovementState(rope.owner)))
        return nullptr;

    if (current)
        reinterpret_cast<ReleaseWire>(image + kReleaseWireRva)(rope.device);
    const auto* actions = LocalPlayerOwner() == rope.owner ? ReadField<const void*>(rope.owner, 0x484) : nullptr;
    if (!actions ||
        ReadField<const void*>(actions, 0xD0) != rope.device || ReadField<const void*>(rope.device, 0x128))
        return nullptr;

    // World impacts go through the real attachment path with empty object and body references.
    const auto attach = reinterpret_cast<AttachWorldAnchor>(image + kAttachWorldAnchorRva);
    attach(rope.device, &rope.anchor, &rope.normal, rope.surface, nullptr, nullptr, nullptr, nullptr);
    return LocalPlayerOwner() == rope.owner ? FixedPlayerWire(rope.device, rope.owner) : nullptr;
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

float FocusedSimulationStep()
{
    DWORD foregroundProcess = 0;
    const HWND foreground = GetForegroundWindow();
    if (!foreground || !GetWindowThreadProcessId(foreground, &foregroundProcess) ||
        foregroundProcess != GetCurrentProcessId())
    {
        return 0.0f;
    }

    auto* clock = ReadField<BYTE*>(image, kGameClockSlotRva);
    if (!clock)
        return 0.0f;

    const float dt = reinterpret_cast<ReadTimestep>(image + kReadTimestepRva)(clock + 4, false);
    return dt > 0.0f && dt <= 0.25f ? dt : 0.0f;
}

bool WingsuitAirState(unsigned state)
{
    constexpr DWORD states[] = {
        0xD964DC, 0xD965C8, 0xD965A4, 0xD96AE4, 0xD968B0, 0xD966D8, 0xD9662C,
        0xD97030, 0xD9683C, 0xD96DCC, 0xD9670C, 0xD96A54, 0xD96E50, 0xD968F0, 0xD96534,
        0xD96E14, 0xD969F4, 0xD96A9C, 0xD96A64, 0xD96FC4, 0xD96BB8, 0xD96B44, 0xD96E9C,
    };
    for (const DWORD address : states)
        if (state && state == ReadField<unsigned>(image, address))
            return true;
    return false;
}

void* WingsuitControls(const BYTE* owner)
{
    const auto* manager = ReadField<const void*>(image, kPlayerManagerSlotRva);
    const auto* entry = manager ? ReadField<const void*>(manager, 0x3570) : nullptr;
    const auto* devices = ReadField<const void*>(image, kInputSettingsSlotRva);
    if (!entry || ReadField<const BYTE*>(entry, 0x48) != owner || !devices)
        return nullptr;
    const auto context = ReadField<unsigned>(devices, 0x164);
    const auto* binding = ReadField<const void*>(entry, 0x188);
    return binding && context != 2 && context != 3 ? ReadField<void*>(binding, 4) : nullptr;
}

unsigned WingPhase(const BYTE* action)
{
    return action ? ReadField<BYTE>(action, 3) & 7u : 0;
}

unsigned BoundWingKey(unsigned action, unsigned nativeDefault)
{
    const auto* devices = ReadField<const void*>(image, kInputSettingsSlotRva);
    if (!devices)
        return nativeDefault;
    const auto begin = ReadField<std::uintptr_t>(devices, 0x16C);
    const auto end = ReadField<std::uintptr_t>(devices, 0x170);
    if (begin && end >= begin && (end - begin) % 8 == 0 && end - begin <= 1024 * 8)
    {
        for (auto entry = begin; entry < end; entry += 8)
        {
            const auto* binding = reinterpret_cast<const void*>(entry);
            if (ReadField<unsigned>(binding, 0) == action)
                return ReadField<unsigned>(binding, sizeof(unsigned));
        }
    }
    return nativeDefault;
}

bool WingKeyDown(void* input, unsigned action, unsigned nativeDefault, int defaultKey)
{
    const auto read = reinterpret_cast<InputAction>(image + kInputActionRva);
    const auto phase = WingPhase(read(input, action));
    return phase == 2 || phase == 3 ||
        ((GetAsyncKeyState(defaultKey) & 0x8000) && BoundWingKey(action, nativeDefault) == nativeDefault);
}

void UpdateWingsuitPrompt(bool show)
{
    auto* manager = ReadField<BYTE*>(image, kUiManagerSlotRva);
    if (!manager)
        return;
    constexpr unsigned noKey = static_cast<unsigned>(-1);
    const auto key = show ? BoundWingKey(wingsuit::kDeployAction, kDeployKey) : noKey;

    // The HUD swaps face-button buffers each frame and clears the new write buffer.
    auto* buttons = manager + 0x1C0;
    const auto writeBuffer = ReadField<BYTE>(buttons, 0) & 1;
    using AssignString = void*(__thiscall*)(void*, const char*);
    const auto assign = ReadField<AssignString>(image, kAssignStringSlotRva);
    if (!assign)
        return;
    constexpr char prompt[] = "Deploy Wingsuit";
    BYTE* emptyLabel = nullptr;
    BYTE* emptyKey = nullptr;
    for (unsigned slot = 0; slot < 6; ++slot)
    {
        auto* label = buttons + 0x70 + slot * 0x38 + writeBuffer * 0x1C;
        auto* keyField = buttons + 0x10 + slot * 8 + writeBuffer * 4;
        const auto length = ReadField<unsigned>(label, 0x14);
        const auto capacity = ReadField<unsigned>(label, 0x18);
        const auto* text = capacity == 15 ? reinterpret_cast<const char*>(label + 4) :
                           capacity > 15 ? ReadField<const char*>(label, 4) : nullptr;
        if (!text)
            continue;
        if (length == sizeof(prompt) - 1 && std::memcmp(text, prompt, sizeof(prompt) - 1) == 0)
        {
            if (key == noKey)
                assign(label, "-1");
            std::memcpy(keyField, &key, sizeof(key));
            return;
        }
        if (key != noKey && !emptyLabel && ReadField<unsigned>(keyField, 0) == noKey &&
            length == 2 && std::memcmp(text, "-1", 2) == 0)
        {
            emptyLabel = label;
            emptyKey = keyField;
        }
    }
    if (emptyLabel)
    {
        assign(emptyLabel, prompt);
        std::memcpy(emptyKey, &key, sizeof(key));
    }
}

bool ReelInputAllowed(void* input)
{
    return nativeReelIn && (!wingsuitInstalled || !input ||
        GetCurrentThreadId() != wingsuitControllerThread.load() || FocusedSimulationStep() <= 0.0f ||
        !WingKeyDown(input, wingsuit::kDeployAction, kDeployKey, 'E'));
}

struct WingRay
{
    Velocity origin;
    Velocity direction;
};

struct WingRayHit
{
    void* object{};
    Velocity normal{};
    float fraction = 1.0f;
    BYTE details[0x1C]{};
};

bool IsWingVegetation(const void* object)
{
    if (!object)
        return false;
    const auto* type = ReadField<const BYTE*>(object, 0);
    // Vegetation patches and breakable trees. Solid trunks still block flight.
    return type == image + 0xB20D78 || type == image + 0xB218A4 || type == image + 0xAC17E4;
}

bool PlayWingRustle(const Velocity& position, float speed)
{
    const auto* sound = ReadField<const void*>(image, 0xEA2B38);
    if (!sound || ReadField<const void*>(sound, 0) != image + 0xB09E1C)
        return false;
    auto* system = ReadField<void*>(sound, 0xD0);
    const auto module = GetModuleHandleW(L"fmod_event.dll");
    if (!system || !module)
        return false;

    using GetEvent = int(WINAPI*)(void*, const char*, unsigned, void**);
    using GetParam = int(WINAPI*)(void*, const char*, void**);
    using SetValue = int(WINAPI*)(void*, float);
    using SetPosition = int(WINAPI*)(void*, const Velocity*, const Velocity*, const Velocity*);
    using Start = int(WINAPI*)(void*);
    static const auto get = reinterpret_cast<GetEvent>(GetProcAddress(module, "_FMOD_EventSystem_GetEvent@16"));
    static const auto param = reinterpret_cast<GetParam>(GetProcAddress(module, "_FMOD_Event_GetParameter@12"));
    static const auto set = reinterpret_cast<SetValue>(GetProcAddress(module, "_FMOD_EventParameter_SetValue@8"));
    static const auto place = reinterpret_cast<SetPosition>(GetProcAddress(module, "_FMOD_Event_Set3DAttributes@16"));
    static const auto start = reinterpret_cast<Start>(GetProcAddress(module, "_FMOD_Event_Start@4"));
    void* event{};
    if (!get || !param || !set || !place || !start ||
        get(system, "Character/Foley/Foliage", 0, &event) != 0 || !event)
        return false;
    const auto configure = [&](const char* name, float value) {
        void* parameter{};
        if (param(event, name, &parameter) == 0 && parameter)
            set(parameter, value);
    };
    configure("speed", std::min(speed, 15.0f));
    configure("vegetation", 0.4f);
    configure("focus", 1.0f);
    place(event, &position, nullptr, nullptr);
    return start(event) == 0;
}

wingsuit::Contact ProbeWingsuit(const BYTE* owner, Velocity position, Velocity velocity)
{
    using namespace wingsuit;
    const float speed = Speed(velocity);
    auto* world = ReadField<void*>(image, 0xD8FFF4);
    if (!world || !(speed > 1.0f && speed < 160.0f))
        return {};

    using InitCollector = void*(__thiscall*)(void*, void*, void*, void*);
    using CastRay = bool(__thiscall*)(void*, const WingRay*, float, float, WingRayHit*, void*, int, int, unsigned);
    const auto init = reinterpret_cast<InitCollector>(image + 0x5ACCA0);
    const auto cast = reinterpret_cast<CastRay>(image + 0x5A9A50);
    const auto direction = Scale(velocity, 1.0f / speed);
    const auto side = Velocity{direction.z, 0.0f, -direction.x};
    const float distance = std::min(15.0f, 1.0f + speed * 0.12f);
    bool foliage = false;
    const auto candidate = [&](Velocity offset) -> Contact {
        alignas(16) BYTE collector[0xA0]{};
        init(collector, nullptr, nullptr, nullptr);
        const void* vtable = image + 0xAC2E18;
        std::memcpy(collector, &vtable, sizeof(vtable));
        const auto collisionGroup = ReadField<unsigned>(owner, 0x30C);
        WingRayHit hit;
        const WingRay ray{Add(position, offset), direction};
        if (!cast(world, &ray, 0.0f, distance, &hit, collector, 1, 1, collisionGroup) ||
            !(hit.fraction >= 0.0f && hit.fraction < 1.0f))
            return {};
        if (hit.fraction * distance <= 1.2f && IsWingVegetation(hit.object))
            foliage = true;
        const float closing = std::max(0.0f, -Dot(direction, hit.normal));
        return {hit.normal, hit.fraction * distance * closing - 0.20f, true};
    };

    Contact nearest = candidate({0.0f, 0.9f, 0.0f});
    for (const float width : {-0.45f, 0.45f})
    {
        const auto edge = candidate(Add({0.0f, 0.72f, 0.0f}, Scale(side, width)));
        if (edge.hit && (!nearest.hit || edge.clearance < nearest.clearance))
            nearest = edge;
    }
    static ULONGLONG nextRustle{};
    const auto now = GetTickCount64();
    if (foliage && now >= nextRustle)
    {
        nextRustle = now + 400;
        const bool played = PlayWingRustle(position, speed);
        if (loggingEnabled)
            Log(played ? "Wingsuit foliage rustle.\r\n" : "Wingsuit foliage event unavailable.\r\n");
    }
    return nearest;
}

struct WingPhysicsSample
{
    std::uint64_t epoch{};
    float dt{};
    bool active{};
    bool launch{};
};

WingPhysicsSample SampleWingsuitPhysics(void* context, const BYTE* input)
{
    if (!wingsuitInstalled || wingsuitObservedContext.load() != context)
        return {};
    const float dt = ReadField<float>(input, 0x88);
    if (!(dt > 0.0f && dt <= 0.125f))
        return {};

    const unsigned state = ReadField<unsigned>(context, 0x10);
    WingPhysicsSample result{};
    AcquireSRWLockExclusive(&wingsuitLock);
    auto& session = wingsuitSession;
    if (session.context == context && !session.suspended)
    {
        result = {wingsuitEpoch, dt, session.active && session.commandReady,
                  session.launchWindow > 0.0f && !session.launched && state == 0};
    }
    ReleaseSRWLockExclusive(&wingsuitLock);
    return result;
}

void FinishWingsuitPhysics(void* context, BYTE* input, Velocity* output, const WingPhysicsSample& sample)
{
    using namespace wingsuit;
    if (sample.dt == 0.0f)
        return;
    const auto dt = sample.dt;
    auto& session = wingsuitSession;
    const unsigned after = ReadField<unsigned>(context, 0x10);
    AcquireSRWLockExclusive(&wingsuitLock);
    if (wingsuitEpoch != sample.epoch || session.context != context || session.suspended)
    {
        ReleaseSRWLockExclusive(&wingsuitLock);
        return;
    }

    session.physics.Observe(after, GetCurrentThreadId());
    if (!sample.active || !session.active || !session.commandReady)
    {
        ReleaseSRWLockExclusive(&wingsuitLock);
        return;
    }

    if (sample.launch && after == 1)
    {
        const float speed = std::max(8.0f, HorizontalSpeed(*output));
        *output = {session.facing.x * speed, 12.0f, session.facing.z * speed};
        session.glideVelocity = *output;
        session.launched = true;
        ReleaseSRWLockExclusive(&wingsuitLock);
        return;
    }

    const bool flightState = CanGlide(session.controlledAir, after);
    const auto measured = ReadField<Velocity>(input, 0xA0);
    const float impactSpeed = session.glideElapsed >= 0.12f && (flightState || after == 0)
        ? ObservedImpactSpeed(session.glideVelocity, measured, session.contact, dt) : 0.0f;
    session.impactCooldown = std::max(0.0f, session.impactCooldown - dt);
    if (impactSpeed > 4.0f && session.impactCooldown == 0.0f)
    {
        session.pendingImpactSpeed = impactSpeed;
        session.impactCooldown = 0.25f;
    }
    bool traceGlide = false;
    bool brakeExit = false;
    float nativeSpeed = 0.0f;
    float carrySpeed = 0.0f;
    float steer = 0.0f;
    float ropePull = 0.0f;
    float bankDegrees = 0.0f;
    float anchorDistance = 0.0f;
    Orbit view{};
    if (flightState)
    {
        const bool entering = session.carry;
        if (entering)
        {
            session.glideVelocity = BeginGlide(session.entryVelocity, session.facing);
            session.carry = false;
        }
        const auto incoming = session.glideVelocity;
        RopeStep rope{};
        if (session.wire && !session.releaseRope)
            rope = ReelSling(session.rope, Subtract(session.anchor, session.position), incoming, dt,
                             session.controls.pitch, session.controls.yaw);
        session.releaseRope = session.releaseRope || rope.release;

        auto velocity = StepFlight(session.flight, wingsuitTuning, wingsuitBooster, session.controls,
                                   incoming, session.facing, rope.acceleration, dt);
        const bool impact = impactSpeed > 0.0f &&
            ResolveContact(velocity, {session.contact.normal, 0.0f, true}, dt);
        session.glideElapsed += dt;
        const bool supported = ReadField<BYTE>(input, 0x41) != 0;
        brakeExit = !impact && BrakedOut(wingsuitTuning, wingsuitBooster, session.flight,
                                        session.controls, velocity, supported);
        const bool finite = std::isfinite(Speed(velocity));
        if (impact || brakeExit || !finite)
        {
            session.active = false;
            session.impact = impact;
            session.redeployDelay = 0.75f;
            session.releaseRope = session.wire != nullptr;
            wingsuitInput.store(nullptr);
        }
        if (finite)
        {
            if (supported && brakeExit)
                velocity.y = std::max(0.0f, velocity.y);
            if (session.contact.hit)
                session.contact.clearance += dt * std::min(0.0f, Dot(velocity, session.contact.normal));
            session.position = Add(session.position, Scale(velocity, dt));
            session.glideVelocity = velocity;
            const float planeSpeed = HorizontalSpeed(velocity);
            if (planeSpeed > 0.7f)
                session.facing = {velocity.x / planeSpeed, 0.0f, velocity.z / planeSpeed};
            *output = velocity;
            if (loggingEnabled)
            {
                const auto now = GetTickCount64();
                if (now >= session.nextFlightTrace || impact || brakeExit)
                {
                    session.nextFlightTrace = now + 700;
                    nativeSpeed = HorizontalSpeed(measured);
                    carrySpeed = HorizontalSpeed(incoming);
                    steer = session.controls.yaw;
                    ropePull = Speed(rope.acceleration);
                    bankDegrees = session.flight.bank / kRadians;
                    anchorDistance = session.wire ? Speed(Subtract(session.anchor, session.position)) : 0.0f;
                    view = session.orbit;
                    traceGlide = true;
                }
            }
        }
    }
    else if (session.launchWindow <= 0.0f)
    {
        session.active = false;
        session.releaseRope = session.wire != nullptr;
        wingsuitInput.store(nullptr);
    }
    ReleaseSRWLockExclusive(&wingsuitLock);

    if (traceGlide)
    {
        char line[220];
        std::snprintf(line, sizeof(line),
                      "Wingsuit glide. Havok %u, measured %.2f, carried %.2f, horizontal %.2f, vertical %.2f, "
                      "heading %.1f, steer %.2f, bank %.1f, rope pull %.2f, anchor %.1f m, camera %u, yaw %.1f, pitch %.1f.\r\n",
                      after, nativeSpeed, carrySpeed, HorizontalSpeed(*output), output->y,
                      std::atan2(output->x, output->z) / kRadians, steer, bankDegrees, ropePull, anchorDistance,
                      unsigned(view.updated != 0), view.look.yaw / kRadians, view.look.pitch / kRadians);
        Log(line);
    }
    if (brakeExit)
        Log("Wingsuit folded after braking below flight speed.\r\n");
}

struct HavokStateCallbacks
{
    DWORD vtable;
    DWORD update;
    DWORD changeState;
};

constexpr HavokStateCallbacks havokCallbacks[]{
    {0xB2667C, 0x5C1F90, 0x5A0D00},
    {0xB26658, 0x5BFDC0, 0x5A0D00},
    {0xB26634, 0x594C40, 0x5B6090},
    {0xB2715C, 0x5970C0, 0x5A0D00},
};

template <size_t State, bool Transition>
void __fastcall UpdateHavokState(void* self, void*, void* context, BYTE* input, Velocity* output)
{
    constexpr auto callbacks = havokCallbacks[State];
    const auto native = reinterpret_cast<HavokStep>(image + (Transition ? callbacks.changeState : callbacks.update));
    if (!context || !input || !output)
    {
        native(self, context, input, output);
        return;
    }

    const auto sample = SampleWingsuitPhysics(context, input);
    if constexpr (Transition)
    {
        const auto wantJump = input[0];
        if (sample.active && sample.launch)
            input[0] = 1;
        native(self, context, input, output);
        if (sample.active && sample.launch)
            input[0] = wantJump;

        // Havok calls Update only if the state after ChangeState matches the previous state.
        if (ReadField<unsigned>(context, 0x10) != ReadField<unsigned>(context, 0x14))
            FinishWingsuitPhysics(context, input, output, sample);
    }
    else
    {
        Velocity requested{};
        const bool carry = CarryCanopyVelocity(context, input, requested);
        const auto wantJump = input[0];
        if (sample.active && sample.launch)
            input[0] = 1;
        native(self, context, input, output);
        if (sample.active && sample.launch)
            input[0] = wantJump;
        if (carry)
            std::memcpy(input + 0x10, &requested, sizeof(requested));
        FinishWingsuitPhysics(context, input, output, sample);
    }
}

void SuspendWingsuit(bool clearOwner)
{
    wingsuitCutOwner.store(nullptr);
    wingsuitInput.store(nullptr);
    wingsuitEligibleInput.store(nullptr);
    wingsuitObservedContext.store(nullptr);
    AcquireSRWLockExclusive(&wingsuitLock);
    if (clearOwner)
        wingsuitSession = {};
    if (!wingsuitSession.suspended)
        ++wingsuitEpoch;
    wingsuitSession.suspended = true;
    wingsuitSession.commandReady = false;
    wingsuitSession.pendingImpactSpeed = 0.0f;
    wingsuitSession.physics = {};
    ReleaseSRWLockExclusive(&wingsuitLock);
}

void ApplyImpactDamage(const BYTE* owner, float before, float speed)
{
    if (speed <= 0.0f || LocalPlayerOwner() != owner || ReadField<BYTE>(owner, 0x40) ||
        ReadField<BYTE>(owner, 0x41) || (ReadField<unsigned>(owner, 0x590) & 0x10))
        return;

    const float health = ReadField<float>(owner, 0xE8);
    const float maximum = ReadField<float>(owner, 0xE4);
    const float target = wingsuit::ImpactHealth(health, before, maximum, speed, wingsuitTuning.impactDamage);
    if (target < health && std::isfinite(target))
    {
        using SetHealth = void(__thiscall*)(void*, float, unsigned);
        reinterpret_cast<SetHealth>(image + 0x3E87A0)(const_cast<BYTE*>(owner), target, 0);
    }
    if (loggingEnabled)
    {
        char line[180];
        std::snprintf(line, sizeof(line), "Wingsuit impact %.2f m/s into surface. Health %.2f, native %.2f, final %.2f of %.2f.\r\n",
                      speed, before, health, ReadField<float>(owner, 0xE8), maximum);
        Log(line);
    }
}

void __fastcall UpdateWingsuit(void* controller)
{
    using namespace wingsuit;
    const auto current = GetCurrentThreadId();
    {
        const auto* player = wingsuitControllerThread.load() == current ? FindLocalPlayer().owner : nullptr;
        const bool ownsInput = player && ReadField<const BYTE*>(controller, 0x40) == player;
        auto* input = ownsInput ? wingsuitInput.load() : nullptr;
        auto* eligible = ownsInput ? wingsuitEligibleInput.load() : nullptr;
        const auto read = reinterpret_cast<InputAction>(image + kInputActionRva);
        static thread_local bool grappleHeld;
        const auto nativeGrapple = input ? WingPhase(read(input, kGrappleAction)) : 0;
        const bool grappleDown = input && FocusedSimulationStep() > 0.0f &&
            WingKeyDown(input, kGrappleAction, kGrappleKey, VK_RBUTTON);
        const unsigned mapped = nativeGrapple >= 2 ? nativeGrapple : grappleDown ? (grappleHeld ? 3u : kPressed) : 0u;
        grappleHeld = grappleDown;
        const OverrideActionPhase grapple(input, 0x51, static_cast<BYTE>(mapped), mapped >= 2);
        const OverrideActionPhase primary(input, 0x0C, 0, mapped >= 2);
        const OverrideActionPhase secondary(input, 0x0F, 0, mapped >= 2);
        void* canopyInput = ownsInput && InParachute(player) ? WingsuitControls(player) : nullptr;
        auto* reelInput = nativeReelIn ? eligible : canopyInput;
        const OverrideActionPhase reel(reelInput, kReelInAction, 0, !ReelInputAllowed(reelInput));
        nextWingsuitAim.load()(controller);
    }
    DWORD expected = 0;
    const auto thread = wingsuitControllerThread.load();
    if (thread && thread != current)
        return;

    const auto* owner = FindLocalPlayer().owner;
    if (!owner)
    {
        if (thread == current)
            SuspendWingsuit(true);
        return;
    }
    if (ReadField<const BYTE*>(controller, 0x40) != owner)
        return;
    if (!thread)
    {
        if (!wingsuitControllerThread.compare_exchange_strong(expected, current))
            return;
        if (!Install())
        {
            Log("Traversal callbacks could not attach on the native player controller thread.\r\n");
            return;
        }
        Log("Traversal callbacks attached on the native player controller thread.\r\n");
        if (!nativeReelIn)
            InstallReelGuard(owner + kCharacterInterfaceOffset);
        if (wingsuitRequested || mode == Mode::GlideCarry || loggingEnabled)
        {
            const bool physicsAttached = InstallCharacterPhysics();
            wingsuitInstalled.store(physicsAttached && wingsuitRequested);
        }
    }
    if (!wingsuitInstalled)
        return;

    const auto dt = FocusedSimulationStep();
    auto* input = dt > 0.0f ? WingsuitControls(owner) : nullptr;
    const auto* character = owner + kCharacterInterfaceOffset;
    const auto* physics = ReadField<const void*>(character, kPhysicsCharacterOffset);
    const auto* context = physics ? ReadField<const void*>(physics, kHavokContextOffset) : nullptr;
    const auto* actions = ReadField<const void*>(owner, 0x484);
    if (!input || !context || !actions || !ReadField<const void*>(owner, 0x48C))
    {
        SuspendWingsuit(false);
        return;
    }

    AcquireSRWLockExclusive(&wingsuitLock);
    auto& session = wingsuitSession;
    if (session.owner != owner || session.context != context)
    {
        session = {};
        ++wingsuitEpoch;
        session.owner = owner;
        session.context = context;
        session.deployHeld = true;
        wingsuitCutOwner.store(nullptr);
        wingsuitInput.store(nullptr);
        wingsuitEligibleInput.store(nullptr);
    }
    session.suspended = false;
    wingsuitObservedContext.store(context);
    const auto observation = session.physics;
    const float impactSpeed = session.pendingImpactSpeed;
    const float beforeImpact = session.healthSample;
    session.pendingImpactSpeed = 0.0f;
    const bool tracking = session.active || session.deployWindow > 0.0f || session.releaseRope || session.impact;
    session.redeployDelay = std::max(0.0f, session.redeployDelay - dt);
    const bool deployReady = session.redeployDelay == 0.0f;
    const bool reportReady = observation.Ready() && !session.reportedReady;
    session.reportedReady = session.reportedReady || reportReady;
    ReleaseSRWLockExclusive(&wingsuitLock);
    ApplyImpactDamage(owner, beforeImpact, impactSpeed);
    if (!observation.Ready())
        return;
    if (reportReady)
    {
        char line[160];
        std::snprintf(line, sizeof(line), "Wingsuit ready at %llu ms. Controller thread %lu, Havok thread %u.\r\n",
                      GetTickCount64(), GetCurrentThreadId(), observation.thread);
        Log(line);
    }

    const bool canopy = InParachute(owner);
    const unsigned state = MovementState(owner);
    const auto havokState = observation.state;
    auto* device = ReadField<void*>(actions, 0xD0);
    const bool reeling = InNativeReel(state) || state == ReadField<unsigned>(image, kStuntReelFlightStateRva);
    const auto* reelWire = reeling && device ? FixedPlayerWire(device, owner) : nullptr;
    const bool controlledAir = WingsuitAirState(state) ||
        (reeling && (reelWire || wingsuitInput.load() == input));
    const bool canGlide = CanGlide(controlledAir, havokState);
    const bool eligible = canopy || canGlide;
    wingsuitEligibleInput.store(eligible ? input : nullptr);

    const bool deploy = WingKeyDown(input, kDeployAction, kDeployKey, 'E');
    const bool boost = wingsuitBooster.enabled && WingKeyDown(input, kBoostAction, kBoostKey, VK_LSHIFT);
    UpdateWingsuitPrompt(eligible && deployReady && !deploy && !tracking);
    if (!deploy && !tracking)
    {
        AcquireSRWLockExclusive(&wingsuitLock);
        session.deployHeld = false;
        session.groundHold = 0.0f;
        session.launchHeld = false;
        session.brakeHeld = false;
        if (wingsuitBooster.enabled && !boost)
        {
            session.flight.charge = std::min(1.0f, session.flight.charge + dt / wingsuitBooster.recharge);
            if (session.flight.charge >= 0.2f)
                session.flight.empty = false;
        }
        ReleaseSRWLockExclusive(&wingsuitLock);
        return;
    }

    const auto read = reinterpret_cast<InputAction>(image + kInputActionRva);
    const auto amount = reinterpret_cast<InputAmount>(image + kInputAmountRva);
    const auto direction = [=](unsigned action, int key) {
        const auto* state = read(input, action);
        const float analog = state ? amount(state) : 0.0f;
        return analog > 0.0f ? analog : (WingKeyDown(input, action, key - 'A', key) ? 1.0f : 0.0f);
    };
    const auto* settings = ReadField<const void*>(image, kInputSettingsSlotRva);
    const bool inverted = settings && ReadField<DWORD>(settings, 0x8C + 0x26 * sizeof(DWORD)) != 0;
    const bool brake = WingKeyDown(input, kBrakeAction, kBrakeKey, VK_LCONTROL);
    const bool chute = Pressed(read(input, kChuteAction)) || Pressed(read(input, 0x92));
    const auto* currentWire = reeling || !device ? reelWire : FixedPlayerWire(device, owner);
    static thread_local TrackedRope pivotAnchor{};
    if (pivotAnchor.owner != owner || pivotAnchor.device != device ||
        GetTickCount64() - pivotAnchor.startedAt > 500)
        pivotAnchor = {};
    const auto position = ReadField<Velocity>(owner, 0x18C);
    auto facing = ReadField<Velocity>(owner, 0x17C);
    facing.y = 0.0f;
    const float heading = HorizontalSpeed(facing);
    facing = heading > 0.1f && heading < 2.0f ? Scale(facing, -1.0f / heading) : Velocity{0, 0, -1};
    Velocity velocity{};
    reinterpret_cast<ReadVelocity>(image + kReadVelocityRva)(const_cast<BYTE*>(character), &velocity);

    bool cut = false;
    bool released = false;
    bool impact = false;
    bool started = false;
    bool folded = false;
    const Controls controls{
        std::clamp(direction(kMoveBackwardAction, 'S') - direction(kMoveForwardAction, 'W'), -1.0f, 1.0f) *
            (inverted ? -1.0f : 1.0f),
        std::clamp(direction(kMoveRightAction, 'D') - direction(kMoveLeftAction, 'A'), -1.0f, 1.0f), brake, boost};
    AcquireSRWLockExclusive(&wingsuitLock);
    session.commandReady = false;
    const bool deployPressed = deploy && !session.deployHeld;
    const bool brakePressed = brake && !session.brakeHeld;
    session.deployHeld = deploy;
    session.brakeHeld = brake;
    session.controls = controls;
    session.controlledAir = controlledAir;
    if (!session.active && session.deployWindow == 0.0f)
        session.facing = facing;
    const bool wasDeploying = session.deployWindow > 0.0f;
    session.deployWindow = std::max(0.0f, session.deployWindow - dt);
    const bool deployExpired = wasDeploying && session.deployWindow == 0.0f;
    session.launchWindow = std::max(0.0f, session.launchWindow - dt);
    session.groundHold = deploy && !session.active && havokState == 0 && actions
                           ? session.groundHold + dt : 0.0f;
    impact = session.impact;
    session.impact = false;
    const bool activeBefore = session.active;

    if (deployPressed && deployReady && !activeBefore && !chute && eligible)
    {
        cut = canopy;
        session.deployWindow = 1.25f;
        session.entryVelocity = cut ? ChuteEntry(velocity, session.facing) : velocity;
        session.carry = true;
    }
    if (!activeBefore && deploy && deployReady && wingsuitBooster.enabled && session.groundHold >= 0.35f &&
        !session.launchHeld && session.flight.charge >= 0.2f && !canopy && !chute)
    {
        session.launchWindow = 0.55f;
        session.launchHeld = true;
        session.launched = false;
        session.carry = false;
        session.glideVelocity = velocity;
        session.flight.charge = std::max(0.0f, session.flight.charge - 0.18f);
        session.active = true;
    }
    if (!deploy)
        session.launchHeld = false;

    if (chute || (activeBefore && (canopy || (!canGlide && session.launchWindow == 0.0f))))
    {
        session.active = false;
        session.deployWindow = 0.0f;
        session.launchWindow = 0.0f;
    }
    else if (session.deployWindow > 0.0f && !canopy && canGlide)
    {
        session.active = true;
        session.deployWindow = 0.0f;
    }
    started = !activeBefore && session.active;
    folded = activeBefore && !session.active;
    if (started)
    {
        session.orbit = {};
        session.nextFlightTrace = 0;
        session.glideElapsed = 0.0f;
        session.flight.bank = 0.0f;
        const auto entry = session.carry ? BeginGlide(session.entryVelocity, session.facing) : session.glideVelocity;
        const float planeSpeed = HorizontalSpeed(entry);
        if (planeSpeed > 0.7f)
            session.facing = {entry.x / planeSpeed, 0.0f, entry.z / planeSpeed};
    }
    const bool dropPivot = (session.active && brakePressed) || (folded && !chute) ||
                           (session.releaseRope && (!currentWire || session.wire == currentWire));
    const auto releasedLine = session.rope;
    released = currentWire && dropPivot;
    session.releaseRope = false;
    const bool active = session.active;
    const auto glideVelocity = session.carry ? BeginGlide(session.entryVelocity, session.facing) : session.glideVelocity;
    if (!active && wingsuitBooster.enabled && !boost)
    {
        session.flight.charge = std::min(1.0f, session.flight.charge + dt / wingsuitBooster.recharge);
        if (session.flight.charge >= 0.2f)
            session.flight.empty = false;
    }
    ReleaseSRWLockExclusive(&wingsuitLock);

    if ((deployPressed && !activeBefore) || deployExpired)
    {
        char line[160];
        std::snprintf(line, sizeof(line),
            "Wingsuit deploy %s. Movement %08X, Havok %u, canopy %u, parachute input %u, eligible %u.\r\n",
            deployPressed ? "pressed" : "timed out", state, havokState, unsigned(canopy), unsigned(chute),
            unsigned(eligible));
        Log(line);
    }
    if (cut || started)
        InstallWingsuitGameplayHooks();
    if (started)
        InstallReelGuard(character, true);
    if (deployExpired || started || chute)
        wingsuitCutOwner.store(nullptr);
    if (cut)
    {
        wingsuitCutOwner.store(owner);
        if (loggingEnabled)
        {
            char line[160];
            std::snprintf(line, sizeof(line), "Chute cut. Facing %.1f, travel %.1f.\r\n",
                          std::atan2(facing.x, facing.z) / kRadians, std::atan2(velocity.x, velocity.z) / kRadians);
            Log(line);
        }
    }

    const bool firing = WingKeyDown(input, kGrappleAction, kGrappleKey, VK_RBUTTON);
    if (chute || dropPivot || firing)
        pivotAnchor = {};
    if (released && FixedPlayerWire(device, owner) == currentWire)
    {
        using ReleasePivot = bool(__cdecl*)(const void*, void*, const void*);
        const auto tether = active ? GetModuleHandleW(L"JC2IndependentTether.asi") : nullptr;
        const auto release = tether
            ? reinterpret_cast<ReleasePivot>(GetProcAddress(tether, "JC2ReleasePivotKeepingPose")) : nullptr;
        if (!release || !release(owner, device, currentWire))
            reinterpret_cast<ReleaseWire>(image + kReleaseWireRva)(device);
    }

    const BYTE* wire = active && !dropPivot && device ? FixedPlayerWire(device, owner) : nullptr;
    bool pivotReattached = false;
    if (active && !wire && pivotAnchor.wire && device && !reeling && !firing &&
        !ReadField<const void*>(device, 0x128))
    {
        wire = ReattachForNativeReel(pivotAnchor);
        pivotReattached = wire != nullptr;
        pivotAnchor = {};
    }
    Velocity anchor{};
    const auto* pivotWire = cut ? currentWire : wire;
    if (pivotWire)
    {
        reinterpret_cast<ReadAnchor>(image + kReadAnchorRva)(device, &anchor);
        const auto* endpoint = ReadField<const void*>(pivotWire, 0x24);
        if (!firing || cut)
            pivotAnchor = {nullptr, pivotWire, anchor, ReadField<Velocity>(endpoint, 0x30),
                           ReadField<unsigned>(endpoint, 0x40), {}, false, owner, device, GetTickCount64(), false, false};
    }
    const auto contact = active && !canopy ? ProbeWingsuit(owner, position, glideVelocity) : Contact{};

    AcquireSRWLockExclusive(&wingsuitLock);
    const bool pivotAttached = wire && session.wire != wire;
    if (!pivotReattached && session.wire != wire)
        session.rope = {};
    session.wire = wire;
    session.anchor = anchor;
    session.contact = contact;
    session.healthSample = ReadField<float>(owner, 0xE8);
    session.position = position;
    session.commandReady = session.active;
    wingsuitInput.store(session.active ? input : nullptr);
    ReleaseSRWLockExclusive(&wingsuitLock);

    if (active && !canopy)
        ApplyWingsuitPose(owner);
    if (started && loggingEnabled)
    {
        char line[160];
        std::snprintf(line, sizeof(line), "Wingsuit deployed. Heading %.1f, speed %.2f m/s, movement %08X.\r\n",
                      std::atan2(glideVelocity.x, glideVelocity.z) / kRadians, Speed(glideVelocity), state);
        Log(line);
    }
    if (pivotAttached)
        Log("Wingsuit fixed grapple engaged as a pivot.\r\n");
    if (folded)
        Log("Wingsuit folded.\r\n");
    if (impact)
        Log("Wingsuit recovered from a solid impact.\r\n");
    if (released && loggingEnabled)
    {
        char line[160];
        std::snprintf(line, sizeof(line), "Wingsuit released grapple (%s) after %.2f s. Start %.1f m, closest %.1f m.\r\n",
                      brakePressed ? "brake" : folded ? "fold" : "reel", releasedLine.elapsed,
                      releasedLine.startDistance, releasedLine.closest);
        Log(line);
    }
}

void InstallWingsuitGameplayHooks()
{
    if (InterlockedExchange(&wingsuitGameplayHooksAttempted, 1))
        return;

    InstallWingsuitPose();

    AcquireSRWLockShared(&wingsuitLock);
    const auto physicsThread = wingsuitSession.physics.thread;
    ReleaseSRWLockShared(&wingsuitLock);
    char line[142];
    std::snprintf(line, sizeof(line), "Wingsuit armed on controller thread %lu; last Havok step on thread %u.\r\n",
                  GetCurrentThreadId(), physicsThread);
    Log(line);
}

void __fastcall TryNativeReel(void* controller)
{
    nextPlayerAim.load()(controller);
    const auto* owner = LocalPlayerOwner();
    if (!owner || ReadField<const void*>(controller, 0x40) != owner)
        return;
    if (loggingEnabled)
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
        if (const auto* rebuilt = ReattachForNativeReel(pending.rope))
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
        const bool started = trackedRope.wire != ropeStep.wire || trackedRope.canopy != ropeStep.canopy ||
                             !SamePoint(trackedRope.anchor, *anchor);
        if (started)
        {
            const auto* endpoint = ReadField<const void*>(ropeStep.wire, 0x24);
            trackedRope = {ropeStep.canopy, ropeStep.wire, *anchor, ReadField<Velocity>(endpoint, 0x30),
                           ReadField<unsigned>(endpoint, 0x40), {}, false, owner, device, GetTickCount64(), false, false};
        }
        ReleaseSRWLockExclusive(&ropeLock);
        if (started && loggingEnabled)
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

bool __fastcall KeepPivotDuringReel(void* action, void*, const BYTE* character)
{
    const auto* owner = LocalPlayerOwner();
    if (owner && character == owner + kCharacterInterfaceOffset)
    {
        const bool canopy = InParachute(owner);
        if (canopy && !nativeReelIn)
            return false;
        const bool parachutePivot = canopy && ropeEnabled && ReadField<BYTE>(owner, 0x47C) && GetCanopy(character);
        if (wingsuitInput.load() || parachutePivot)
        {
            const auto* actions = ReadField<const void*>(owner, 0x484);
            const auto* device = actions ? ReadField<const void*>(actions, 0xD0) : nullptr;
            if (device && FixedPlayerWire(device, owner))
                return false;
        }
    }

    return reinterpret_cast<ReelAvailable>(image + kReelAvailableRva)(action, character);
}

bool SwapSlot(DWORD rva, void* replacement, const void* expected)
{
    auto* slot = reinterpret_cast<void* volatile*>(const_cast<BYTE*>(image + rva));
    DWORD oldProtection;
    if (!VirtualProtect(const_cast<void**>(slot), sizeof(void*), PAGE_READWRITE, &oldProtection))
        return false;

    const auto previous = InterlockedCompareExchangePointer(slot, replacement, const_cast<void*>(expected));
    DWORD ignored;
    VirtualProtect(const_cast<void**>(slot), sizeof(void*), oldProtection, &ignored);
    return previous == expected;
}

bool CallbackFromModule(const void* callback, HMODULE module)
{
    MEMORY_BASIC_INFORMATION page{};
    return module && VirtualQuery(callback, &page, sizeof(page)) &&
        page.AllocationBase == module && page.State == MEM_COMMIT && page.Protect == PAGE_EXECUTE_READ;
}

LocalPlayer FindLocalPlayer()
{
    __try
    {
        const auto* owner = LocalPlayerOwner();
        const auto* actions = owner ? ReadField<const void*>(owner, 0x484) : nullptr;
        const auto* device = actions ? ReadField<const void*>(actions, 0xD0) : nullptr;
        if (device && ReadField<const BYTE*>(device, 0) == image + kDeviceVtableRva &&
            ReadField<const void*>(device, 0x1F4) == owner)
            return {owner, device};
        return {};
    }
    __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION || GetExceptionCode() == EXCEPTION_IN_PAGE_ERROR
        ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH)
    {
        return {};
    }
}

bool AttachLocalPlayerAim(const void* aim)
{
    AcquireSRWLockExclusive(&playerAimSlotLock);
    const auto* original = aim == reinterpret_cast<const void*>(&TryNativeReel)
        ? reinterpret_cast<const void*>(nextPlayerAim.load()) : aim;
    const auto tether = GetModuleHandleW(L"JC2IndependentTether.asi");
    const bool supported = tether ? CallbackFromModule(original, tether) :
        original == image + kPlayerAimRva ||
            CallbackFromModule(original, GetModuleHandleW(L"JC2AdvancedConfiguratorCore.dll"));
    bool attached = false;
    if (supported)
    {
        nextWingsuitAim.store(reinterpret_cast<PlayerAim>(const_cast<void*>(aim)));
        attached = SwapSlot(kPlayerAimSlotRva, reinterpret_cast<void*>(&UpdateWingsuit), aim);
    }
    ReleaseSRWLockExclusive(&playerAimSlotLock);
    return attached;
}

DWORD WINAPI WaitForLocalPlayer(void*)
{
    LocalPlayer previous{};
    const void* previousAim = nullptr;
    for (;;)
    {
        const auto player = FindLocalPlayer();
        const auto* aim = ReadField<const void*>(image, kPlayerAimSlotRva);
        if (player.owner && player.owner == previous.owner && player.device == previous.device &&
            aim == previousAim && AttachLocalPlayerAim(aim))
        {
            Log("Local player found. Waiting for the native controller update.\r\n");
            return 0;
        }
        previous = player;
        previousAim = aim;
        Sleep(50);
    }
}

void WatchForLocalPlayer()
{
    const auto worker = CreateThread(nullptr, 0, &WaitForLocalPlayer, nullptr, 0, nullptr);
    if (!worker)
    {
        Log("Could not start the local player watcher.\r\n");
        return;
    }
    CloseHandle(worker);
    Log("Waiting for the local player before attaching the character physics hook.\r\n");
}

bool InstallCharacterPhysics()
{
    using Wrapper = void(__fastcall*)(void*, void*, void*, BYTE*, Velocity*);
    constexpr Wrapper updates[]{&UpdateHavokState<0, false>, &UpdateHavokState<1, false>,
        &UpdateHavokState<2, false>, &UpdateHavokState<3, false>};
    constexpr Wrapper transitions[]{&UpdateHavokState<0, true>, &UpdateHavokState<1, true>,
        &UpdateHavokState<2, true>, &UpdateHavokState<3, true>};
    static_assert(std::size(updates) == std::size(havokCallbacks) && std::size(transitions) == std::size(havokCallbacks));

    bool attached = true;
    for (size_t i = 0; i < std::size(havokCallbacks); ++i)
    {
        const auto& state = havokCallbacks[i];
        attached &= SwapSlot(state.vtable + 0x18, reinterpret_cast<void*>(updates[i]), image + state.update);
        attached &= SwapSlot(state.vtable + 0x1C, reinterpret_cast<void*>(transitions[i]), image + state.changeState);
    }
    Log(attached ? "Character physics attached through the native Havok state callbacks.\r\n" :
                   "Some native Havok state callbacks were unavailable.\r\n");
    return attached;
}

bool WantsWingsuitPose(const void* context)
{
    const auto* owner = context ? ReadField<const BYTE*>(context, 0x10) : nullptr;
    AcquireSRWLockShared(&wingsuitLock);
    const bool wantsPose = owner && wingsuitSession.owner == owner && !wingsuitSession.suspended &&
        (wingsuitSession.active || wingsuitSession.deployWindow > 0.0f);
    ReleaseSRWLockShared(&wingsuitLock);
    return wantsPose;
}

bool __fastcall WingsuitRayFan(const void* condition, void*, const void* context)
{
    const float distance = ReadField<float>(condition, 0x18);
    const float originY = ReadField<float>(condition, 0x20);
    const float originZ = ReadField<float>(condition, 0x24);
    if (ReadField<int>(condition, 0x2C) == 5 && ReadField<float>(condition, 0x1C) == 0.0f &&
        !ReadField<BYTE>(condition, 0x28) &&
        ((distance == 30.0f && originY == 1.5f && (originZ == 0.0f || originZ == -0.5f)) ||
         (distance == 3.5f && originY == 1.0f && originZ == 0.0f)) && WantsWingsuitPose(context))
        return true;
    return nextWingRayFan(condition, context);
}

bool __fastcall WingsuitForwardFan(const void* condition, void*, const void* context)
{
    const auto distance = ReadField<float>(condition, 0x08);
    const bool inverted = ReadField<BYTE>(condition, 0x0C) != 0;
    if (ReadField<int>(condition, 0x10) == 10 && inverted && (distance == 30.0f || distance == 60.0f) &&
        WantsWingsuitPose(context))
        return distance == 60.0f;
    return nextWingForwardFan(condition, context);
}

bool __fastcall WingsuitAboveWater(const void* condition, void*, const void* context)
{
    if (ReadField<float>(condition, 0x08) == 28.5f && ReadField<BYTE>(condition, 0x0C) && WantsWingsuitPose(context))
        return true;
    return nextWingAboveWater(condition, context);
}

struct AirBasis
{
    float rows[4][4];
};

void SetAirBasis(AirBasis& basis, float heading, float pitch, float bank)
{
    const float sine = std::sin(heading);
    const float cosine = std::cos(heading);
    const float rise = std::sin(pitch);
    const float flat = std::cos(pitch);
    const Velocity right{cosine, 0.0f, -sine};
    const Velocity up{-sine * rise, flat, -cosine * rise};
    const Velocity forward{sine * flat, rise, cosine * flat};
    const auto rolledRight = wingsuit::Subtract(wingsuit::Scale(right, std::cos(bank)),
                                                wingsuit::Scale(up, std::sin(bank)));
    const auto rolledUp = wingsuit::Add(wingsuit::Scale(up, std::cos(bank)),
                                       wingsuit::Scale(right, std::sin(bank)));
    std::memcpy(basis.rows[0], &rolledRight, sizeof(rolledRight));
    std::memcpy(basis.rows[1], &rolledUp, sizeof(rolledUp));
    std::memcpy(basis.rows[2], &forward, sizeof(forward));
}

void __fastcall UpdateWingsuitSkyDive(void* controller, void*, const void* playerRef, void* input)
{
    const auto native = reinterpret_cast<CanopyGlide>(image + kSkyDiveUpdateRva);
    const auto* owner = wingsuitInput.load() && GetCurrentThreadId() == wingsuitControllerThread.load()
        ? LocalPlayerOwner() : nullptr;
    const auto* character = owner && playerRef ? ReadField<const BYTE*>(playerRef, 0) : nullptr;
    if (!owner || character != owner + kCharacterInterfaceOffset)
    {
        native(controller, playerRef, input);
        return;
    }

    auto* controlled = const_cast<BYTE*>(character);
    Velocity measured{};
    reinterpret_cast<ReadVelocity>(image + kReadVelocityRva)(controlled, &measured);
    native(controller, playerRef, input);
    if (LocalPlayerOwner() != owner || InParachute(owner) || !WingsuitAirState(MovementState(owner)))
        return;

    ApplyWingsuitPose(owner);
    if (wingsuitInput.load() && std::isfinite(wingsuit::Speed(measured)))
        reinterpret_cast<WriteVelocity>(image + kWriteVelocityRva)(controlled, &measured);
}

void ApplyWingsuitPose(const BYTE* owner)
{
    AcquireSRWLockShared(&wingsuitLock);
    const auto& session = wingsuitSession;
    const bool active = session.owner == owner && session.active && session.commandReady && !session.suspended;
    const auto velocity = session.carry ? wingsuit::BeginGlide(session.entryVelocity, session.facing) :
                                          session.glideVelocity;
    const auto heading = std::atan2(-session.facing.x, -session.facing.z);
    const auto bank = session.flight.bank;
    ReleaseSRWLockShared(&wingsuitLock);
    if (!active || !std::isfinite(wingsuit::Speed(velocity)))
        return;

    auto pose = ReadField<AirBasis>(owner, 0x15C);
    const float pitch = 0.30f * std::atan2(velocity.y, std::max(1.0f, HorizontalSpeed(velocity)));
    SetAirBasis(pose, heading, -pitch, bank);
    auto* controlled = const_cast<BYTE*>(owner + kCharacterInterfaceOffset);
    using SubmitPose = void(__thiscall*)(void*, const AirBasis*, bool);
    reinterpret_cast<SubmitPose>(image + kSubmitAirPoseRva)(controlled, &pose, true);
}

void __fastcall UpdateWingsuitCamera(void* camera, void*, void* frame)
{
    const auto next = nextFreefallCamera.load();
    if (!frame || !wingsuitInput.load())
    {
        next(camera, frame);
        return;
    }

    auto primary = ReadField<AirBasis>(frame, 0);
    auto secondary = ReadField<AirBasis>(frame, 0x40);
    const auto originalAxes = ReadField<wingsuit::CameraAxes>(camera, 8);
    const float height = primary.rows[3][1];
    const float rightX = primary.rows[0][0];
    const float rightZ = primary.rows[0][2];
    if (!std::isfinite(height) || !std::isfinite(rightX) || !std::isfinite(rightZ) ||
        rightX * rightX + rightZ * rightZ < 0.01f)
    {
        next(camera, frame);
        return;
    }

    // Keep the same world reference across freefall camera swaps and frame gaps.
    const auto now = GetTickCount64();
    AcquireSRWLockExclusive(&wingsuitLock);
    auto& saved = wingsuitSession.orbit;
    if (!saved.updated)
    {
        saved.heading = std::atan2(-rightZ, rightX);
        saved.height = height;
        saved.look = originalAxes.look;
    }
    const float elapsed = static_cast<float>(now - saved.updated);
    const float lag = (saved.height - height) * std::exp(-elapsed / 95.0f);
    saved.height = height + std::clamp(lag, -1.1f, 1.1f);
    saved.updated = now;
    const auto orbit = saved;
    ReleaseSRWLockExclusive(&wingsuitLock);

    SetAirBasis(primary, orbit.heading, 0.0f, 0.0f);
    SetAirBasis(secondary, orbit.heading, 0.0f, 0.0f);
    primary.rows[3][1] = orbit.height;
    secondary.rows[3][1] += orbit.height - height;
    auto* frameBytes = static_cast<BYTE*>(frame);
    std::memcpy(frameBytes, &primary, sizeof(primary));
    std::memcpy(frameBytes + 0x40, &secondary, sizeof(secondary));

    auto distance = ReadField<Velocity>(frame, 0x88);
    distance.z *= wingsuitCameraDistance;
    std::memcpy(frameBytes + 0x88, &distance, sizeof(distance));

    // Keep native look deltas and collision while suspending body-relative recenter and movement springs.
    constexpr DWORD springFields[]{0x2C, 0x3C, 0x40, 0x54, 0x64, 0x74, 0x78};
    float original[std::size(springFields)];
    auto* cameraBytes = static_cast<BYTE*>(camera);
    auto axes = originalAxes;
    axes.look = orbit.look;
    axes.FreeYaw();
    std::memcpy(cameraBytes + 8, &axes, sizeof(axes));
    for (size_t i = 0; i < std::size(springFields); ++i)
    {
        original[i] = ReadField<float>(camera, springFields[i]);
        constexpr float zero = 0.0f;
        std::memcpy(cameraBytes + springFields[i], &zero, sizeof(zero));
    }
    reinterpret_cast<FreefallCamera>(image + kFreefallCameraRva)(camera, frame);
    for (size_t i = 0; i < std::size(springFields); ++i)
        std::memcpy(cameraBytes + springFields[i], &original[i], sizeof(original[i]));

    auto restored = originalAxes;
    restored.look = ReadField<wingsuit::LookAngles>(camera, 8);
    std::memcpy(cameraBytes + 8, &restored, sizeof(restored));
    AcquireSRWLockExclusive(&wingsuitLock);
    if (saved.updated == now && std::isfinite(restored.look.pitch) && std::isfinite(restored.look.yaw))
        saved.look = restored.look;
    ReleaseSRWLockExclusive(&wingsuitLock);
}

void InstallWingsuitPose()
{
    if (InterlockedExchange(&wingsuitPoseAttempted, 1))
        return;

    const auto fallingControl = GetModuleHandleW(L"JC2FallingControl.asi");
    const auto attach = [&](DWORD slot, DWORD native, const void* replacement, CheckCondition& next) {
        const auto* current = ReadField<const void*>(image, slot);
        MEMORY_BASIC_INFORMATION page{};
        if (current != image + native &&
            (!fallingControl || !VirtualQuery(current, &page, sizeof(page)) ||
             page.AllocationBase != fallingControl || page.Protect != PAGE_EXECUTE_READ))
            return false;
        next = reinterpret_cast<CheckCondition>(const_cast<void*>(current));
        return SwapSlot(slot, const_cast<void*>(replacement), current);
    };
    const bool ray = attach(0xAB82D0, 0x317C60, reinterpret_cast<const void*>(&WingsuitRayFan), nextWingRayFan);
    const bool fan = attach(0xAB7420, 0x399600, reinterpret_cast<const void*>(&WingsuitForwardFan), nextWingForwardFan);
    const bool water = attach(0xAB74F8, 0x19A1E0, reinterpret_cast<const void*>(&WingsuitAboveWater), nextWingAboveWater);
    Log(ray && fan && water ? "Wingsuit skydive transitions installed.\r\n" :
                             "Wingsuit skydive conditions partially unavailable.\r\n");

    const bool pose = SwapSlot(kSkyDiveUpdateSlotRva, reinterpret_cast<void*>(&UpdateWingsuitSkyDive),
                               image + kSkyDiveUpdateRva);
    const auto* camera = ReadField<const void*>(image, kFreefallCameraSlotRva);
    bool orbit = false;
    if (camera == image + kFreefallCameraRva || CallbackFromModule(camera, fallingControl))
    {
        nextFreefallCamera.store(reinterpret_cast<FreefallCamera>(const_cast<void*>(camera)));
        orbit = SwapSlot(kFreefallCameraSlotRva, reinterpret_cast<void*>(&UpdateWingsuitCamera), camera);
    }
    Log(pose ? "Wingsuit flight pose attached.\r\n" : "Wingsuit flight pose could not attach.\r\n");
    Log(orbit ? "Wingsuit orbit camera attached.\r\n" : "Wingsuit orbit camera could not attach.\r\n");
}

void* __fastcall TraceWireDeletion(void* wire, void*, unsigned flags)
{
    AcquireSRWLockShared(&ropeLock);
    const bool tracked = wire == trackedRope.wire || wire == transferredReel.wire || wire == reelHandoff.rope.wire;
    ReleaseSRWLockShared(&ropeLock);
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

    return reinterpret_cast<DeleteWire>(image + kDeleteWireRva)(wire, flags);
}

void InstallReelHandoff()
{
    AcquireSRWLockExclusive(&playerAimSlotLock);
    const auto* aim = ReadField<const void*>(image, kPlayerAimSlotRva);
    const bool known = aim == image + kPlayerAimRva || aim == reinterpret_cast<const void*>(&UpdateWingsuit) ||
        CallbackFromModule(aim, GetModuleHandleW(L"JC2IndependentTether.asi"));
    bool attached = false;
    if (known)
    {
        nextPlayerAim.store(reinterpret_cast<PlayerAim>(const_cast<void*>(aim)));
        attached = SwapSlot(kPlayerAimSlotRva, reinterpret_cast<void*>(&TryNativeReel), aim);
        if (!attached)
            nextPlayerAim.store(nullptr);
    }
    ReleaseSRWLockExclusive(&playerAimSlotLock);

    if (attached)
        Log("Native reel handoff attached to the player aim callback.\r\n");
    else if (!known)
        Log("Native reel handoff skipped because an unknown patch owns the player aim callback.\r\n");
    else
        Log("Native reel handoff could not install its player callback.\r\n");
}

void InstallReelGuard(const BYTE* character, bool activeWingsuit)
{
    if (InterlockedCompareExchange(&reelGuardAttempted, 0, 0) != 0)
        return;

    const auto* owner = LocalPlayerOwner();
    if (!owner || character != owner + kCharacterInterfaceOffset ||
        (nativeReelIn && !activeWingsuit && !GetCanopy(character)) ||
        InterlockedCompareExchange(&reelGuardAttempted, 1, 0) != 0)
    {
        return;
    }

    const bool guarded = SwapSlot(kReelAvailableSlotRva, reinterpret_cast<void*>(&KeepPivotDuringReel),
                                  image + kReelAvailableRva);
    Log(guarded ? "Native reel availability callback attached.\r\n"
                : "Native reel availability callback could not attach.\r\n");
    if (guarded && nativeReelIn && ropeEnabled)
        InstallReelHandoff();
    if (loggingEnabled && ropeEnabled && !SwapSlot(kWireVtableRva, reinterpret_cast<void*>(&TraceWireDeletion), image + kDeleteWireRva))
        Log("Native wire deletion diagnostics could not attach.\r\n");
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

    if (!TakeRope(canopy).wire || !loggingEnabled)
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
        const auto now = loggingEnabled ? GetTickCount64() : 0;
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
    if (loggingEnabled)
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

void SubmitGlideVelocity(void* character, const Velocity* velocity)
{
    Velocity balanced;
    if (ropeEnabled && ropeStep.character == character)
    {
        balanced = *velocity;
        ApplyRopeVelocity(balanced);
        if (BalancedGlideActive())
            LimitFreeGlide(character, balanced);
        if (balanced.x != velocity->x || balanced.y != velocity->y || balanced.z != velocity->z)
            reinterpret_cast<WriteVelocity>(image + kWriteVelocityRva)(character, &balanced);
        velocity = &balanced;
    }
    if (ropeEnabled)
        FinishRopeStep(character, *velocity);
    if (handoff.character != character || (!handoff.traceActive && mode != Mode::GlideCarry))
        return;

    const ULONGLONG commandAt = loggingEnabled ? GetTickCount64() : 0;
    AcquireSRWLockExclusive(&physicsTraceLock);
    if (physicsTrace.launchId == handoff.launchId)
    {
        physicsTrace.commandAt = commandAt;
        physicsTrace.command = *velocity;
        physicsTrace.commandPending = true;
    }
    ReleaseSRWLockExclusive(&physicsTraceLock);
    if (!handoff.traceActive)
        return;

    const float output = HorizontalSpeed(*velocity);
    if (handoff.traceSample)
    {
        handoff.traceSample = false;
        handoff.nextTraceMs = handoff.traceElapsedMs + kTraceIntervalMs;
        char line[256];
        std::snprintf(line, sizeof(line),
                      "Glide +%llu ms (step %.3f ms): previous output %.2f, physics input %.2f, "
                      "after force integration %.2f, after constraints %.2f, vertical output %.2f.\r\n",
                      handoff.traceElapsedMs, glideTimestep * 1000.0, handoff.previousOutput,
                      handoff.traceInput, handoff.traceIntegrated, output, velocity->y);
        Log(line);
    }
    handoff.previousOutput = output;
}

bool SupportedImage()
{
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(image);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < static_cast<LONG>(sizeof(*dos)) ||
        dos->e_lfanew > 0x1000 - static_cast<LONG>(sizeof(IMAGE_NT_HEADERS32)))
    {
        return false;
    }

    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(image + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.Machine != IMAGE_FILE_MACHINE_I386 ||
        nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC ||
        nt->FileHeader.TimeDateStamp != kImageTimestamp || nt->OptionalHeader.SizeOfImage != kImageSize)
    {
        return false;
    }

    return ReadField<const BYTE*>(image, kCanopyGlideSlotRva) == image + kCanopyGlideRva &&
        ReadField<const BYTE*>(image, kCanopyLaunchSlotRva) == image + kCanopyLaunchRva &&
        ((mode != Mode::GlideCarry && !ropeEnabled) ||
           (ReadField<const BYTE*>(image, kCanopyCloseSlotRva) == image + kCanopyCloseRva &&
            ReadField<const BYTE*>(image, kCanopyCloseSlotRva + sizeof(void*)) == image + kCanopyCloseNowRva));
}

bool Install()
{
    if (!SwapSlot(kCanopyLaunchSlotRva, reinterpret_cast<void*>(&UpdateCanopyLaunch), image + kCanopyLaunchRva) ||
        !SwapSlot(kCanopyGlideSlotRva, reinterpret_cast<void*>(&UpdateCanopyGlide), image + kCanopyGlideRva))
        return false;
    if (mode != Mode::GlideCarry && !ropeEnabled)
        return true;
    if (!SwapSlot(kCanopyCloseSlotRva, reinterpret_cast<void*>(&CloseTrackedCanopy), image + kCanopyCloseRva))
        return false;
    if (SwapSlot(kCanopyCloseSlotRva + sizeof(void*), reinterpret_cast<void*>(&CloseTrackedCanopyNow),
                 image + kCanopyCloseNowRva))
        return true;

    SwapSlot(kCanopyCloseSlotRva, const_cast<BYTE*>(image + kCanopyCloseRva),
             reinterpret_cast<const void*>(&CloseTrackedCanopy));
    return false;
}

}

extern "C" __declspec(dllexport) bool __cdecl JC2WingsuitKeepsGrapplePivot(const void* owner, const void* device,
                                                                         const void* wire)
{
    if (!owner || !device || !wire || GetCurrentThreadId() != wingsuitControllerThread.load() || !wingsuitInput.load())
        return false;

    AcquireSRWLockShared(&wingsuitLock);
    const bool active = wingsuitSession.owner == owner && wingsuitSession.active && !wingsuitSession.suspended;
    ReleaseSRWLockShared(&wingsuitLock);
    return active && FixedPlayerWire(device, static_cast<const BYTE*>(owner)) == wire;
}

extern "C" __declspec(dllexport) void __cdecl InitializeASI()
{
    if (InterlockedExchange(&initialized, 1) != 0)
        return;

    LoadSettings();
    if (mode == Mode::Native && !loggingEnabled && !ropeEnabled && !wingsuitRequested && nativeReelIn)
        return;
    image = reinterpret_cast<const BYTE*>(GetModuleHandleW(nullptr));
    if (!image || !SupportedImage())
    {
        Log("JC2 Parachute Momentum Fix: unsupported executable or overlapping patch.\r\n");
        return;
    }

    Log(ropeEnabled ? "Parachute rope grappling is enabled.\r\n" : "Parachute rope grappling is disabled.\r\n");
    Log(nativeReelIn ? "Native Reel In is enabled.\r\n" : "Native Reel In is disabled.\r\n");
    Log(BalancedGlideActive() ? "Balanced free glide is enabled.\r\n" : "Balanced free glide is disabled.\r\n");
    Log("JC2 Parachute Momentum Fix " JC2_FIX_VERSION " waiting for the native player controller.\r\n");
    WatchForLocalPlayer();
}
