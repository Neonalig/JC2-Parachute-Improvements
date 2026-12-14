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
constexpr DWORD kDetachRva = 0x33A670;
constexpr DWORD kReadVelocityRva = 0x4A0BD0;
constexpr DWORD kWriteVelocityRva = 0x467FA0;
constexpr DWORD kReadTimestepRva = 0x0D3690;
constexpr DWORD kNormalizeVelocityRva = 0x067EE0;
constexpr DWORD kUpdateCharacterStateRva = 0x5C48A0;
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
constexpr DWORD kFlyingState = 4;
constexpr DWORD kReadAnchorRva = 0x278000;
constexpr DWORD kCopyVectorRva = 0x01F780;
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
constexpr DWORD kParachuteToFreefallStateRva = 0xD96DCC;
constexpr DWORD kAttachWorldAnchorRva = 0x138470;
constexpr DWORD kDeleteWireRva = 0x16B250;
constexpr DWORD kInputActionRva = 0x584140;
constexpr DWORD kInputAmountRva = 0x380730;
constexpr DWORD kInputSettingsSlotRva = 0xD96074;
constexpr DWORD kGameClockSlotRva = 0xD8FD24;
constexpr unsigned kMoveForwardAction = 0x1E;
constexpr unsigned kMoveBackwardAction = 0x1F;
constexpr unsigned kChuteAction = 0x47;
constexpr unsigned kReelInAction = 0x52;
constexpr BYTE kPressed = 2;
constexpr DWORD kWallMovementRva = 0x3EBC20;
constexpr float kReelHandoffSeconds = 0.9f;
constexpr float kReelRetrySeconds = 0.04f;
constexpr DWORD kPlayerManagerSlotRva = 0xD8FB24;
constexpr DWORD kPlayerVtableRva = 0xAB881C;
constexpr DWORD kDeviceVtableRva = 0xABA968;
constexpr DWORD kWireVtableRva = 0xABA9C8;
constexpr std::uintptr_t kEndpointSize = 0x5C;

using Detach = bool(__thiscall*)(void*, int);
using ReadVelocity = Velocity*(__thiscall*)(void*, Velocity*);
using WriteVelocity = void(__thiscall*)(void*, const Velocity*);
using ReadTimestep = float(__thiscall*)(void*, bool);
using NormalizeVelocity = Velocity*(__thiscall*)(Velocity*);
using UpdateCharacterState = void(__thiscall*)(void*, const BYTE*, Velocity*);
using CloseCanopy = void(__thiscall*)(void*);
using ReadAnchor = Velocity*(__thiscall*)(void*, Velocity*);
using CopyVector = Velocity*(__thiscall*)(Velocity*, Velocity*, const Velocity*);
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
std::uintptr_t detachEntry;
std::uintptr_t readVelocityEntry;
std::uintptr_t writeVelocityEntry;
std::uintptr_t readTimestepEntry;
std::uintptr_t inputActionEntry;
std::uintptr_t readAnchorEntry;
std::uintptr_t copyVectorEntry;
std::uintptr_t normalizeVelocityEntry;
std::uintptr_t releaseWireEntry;
HANDLE logFile = INVALID_HANDLE_VALUE;
volatile LONG initialized;
Mode mode = Mode::GlideCarry;
bool loggingEnabled;
bool ropeEnabled;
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
wingsuit::Booster wingsuitBooster;
wingsuit::Session wingsuitSession;
SRWLOCK wingsuitLock = SRWLOCK_INIT;
std::atomic<void*> wingsuitInput{};
std::atomic<void*> wingsuitEligibleInput{};
std::atomic<const void*> wingsuitObservedContext{};
std::atomic<DWORD> wingsuitControllerThread{};
std::uint64_t wingsuitEpoch{};
LONG wingsuitGameplayHooksAttempted;
std::atomic<bool> wireReleaseGuardsActive{};
LONG wingsuitPoseAttempted;
using CheckCondition = bool(__thiscall*)(const void*, const void*);
CheckCondition nextWingRayFan;
CheckCondition nextWingForwardFan;
CheckCondition nextWingAboveWater;

void InstallWireReleaseGuards();
void InstallWingsuitPose();
void InstallWingsuitGameplayHooks();
bool InstallCharacterPhysics();

struct LocalPlayer
{
    const BYTE* owner;
    const void* device;
};

LocalPlayer FindLocalPlayer();
void __fastcall DeferCloseRangeRelease(void* device);
bool UpdateWingsuitPhysics(void* context, BYTE* input, Velocity* output, UpdateCharacterState update);
bool ActiveWingsuit(const BYTE* owner);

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
    if (rope.wire && rope.manualCut && callerRva == kParachuteExitCallerRva && nextPlayerAim.load())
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

void __fastcall TraceCharacterState(void* context, void*, BYTE* input, Velocity* output)
{
    const auto update = reinterpret_cast<UpdateCharacterState>(image + kUpdateCharacterStateRva);
    if (wingsuitInstalled && UpdateWingsuitPhysics(context, input, output, update))
        return;
    if (!loggingEnabled && mode != Mode::GlideCarry)
    {
        update(context, input, output);
        return;
    }

    AcquireSRWLockExclusive(&physicsTraceLock);
    const auto trace = physicsTrace;
    if (context == trace.context)
        physicsTrace.commandPending = false;
    ReleaseSRWLockExclusive(&physicsTraceLock);
    const ULONGLONG now = loggingEnabled ? GetTickCount64() : 0;
    const ULONGLONG elapsed = now - trace.startedAt;
    const bool sample = loggingEnabled && elapsed <= kTraceWindowMs;
    if (context != trace.context || (!sample && !trace.canopy))
    {
        update(context, input, output);
        return;
    }

    const DWORD before = ReadField<DWORD>(context, 0x10);
    const BYTE fly = ReadField<BYTE>(input, 0x40);
    const bool flying = before == kFlyingState && fly;
    const bool parachutePhysicsStep = trace.canopy && flying;
    if (trace.canopy && flying != trace.sawFlying)
    {
        AcquireSRWLockExclusive(&physicsTraceLock);
        if (physicsTrace.context == context && physicsTrace.launchId == trace.launchId &&
            physicsTrace.canopy == trace.canopy)
        {
            if (flying)
                physicsTrace.sawFlying = true;
            else
                physicsTrace.canopy = nullptr;
        }
        ReleaseSRWLockExclusive(&physicsTraceLock);
    }
    const auto requested = ReadField<Velocity>(input, 0x10);
    const auto incoming = ReadField<Velocity>(input, 0xA0);
    Velocity used = requested;
    const ULONGLONG commandAge = now - trace.commandAt;
    const bool carried = parachutePhysicsStep &&
                         !trace.commandPending && KeepIncomingGlide(used, incoming);
    if (carried)
        std::memcpy(input + 0x10, &used, sizeof(used));
    update(context, input, output);
    if (carried)
        std::memcpy(input + 0x10, &requested, sizeof(requested));
    if (!sample)
        return;

    const DWORD after = ReadField<DWORD>(context, 0x10);
    if (before == after && elapsed < trace.nextSampleMs)
        return;

    AcquireSRWLockExclusive(&physicsTraceLock);
    if (physicsTrace.context == context && physicsTrace.launchId == trace.launchId)
        physicsTrace.nextSampleMs = elapsed + kTraceIntervalMs;
    ReleaseSRWLockExclusive(&physicsTraceLock);

    char line[320];
    std::snprintf(line, sizeof(line),
                  "Havok +%llu ms (step %.3f ms): state %lu->%lu, fly %u, canopy tracked %u, "
                  "last glide command %.2f (%llu ms old), requested %.2f, incoming %.2f, "
                  "used %.2f, written %.2f%s.\r\n",
                  elapsed, ReadField<float>(input, 0x88) * 1000.0, before, after,
                  static_cast<unsigned>(fly), static_cast<unsigned>(trace.canopy != nullptr),
                  HorizontalSpeed(trace.command), commandAge,
                  HorizontalSpeed(requested), HorizontalSpeed(incoming), HorizontalSpeed(used),
                  HorizontalSpeed(*output), carried ? " (kept incoming glide)" : "");
    Log(line);
}

bool __fastcall CaptureBeforeDetach(void* owner, void*, int reason)
{
    if (!loggingEnabled && (mode == Mode::Native || mode == Mode::GlideCarry))
        return reinterpret_cast<Detach>(detachEntry)(owner, reason);

    auto* character = static_cast<BYTE*>(owner) + kCharacterInterfaceOffset;
    handoff = {};
    handoff.character = character;
    reinterpret_cast<ReadVelocity>(readVelocityEntry)(character, &handoff.beforeDetach);
    handoff.pendingSample = true;
    return reinterpret_cast<Detach>(detachEntry)(owner, reason);
}

Velocity* __fastcall ReadLaunchVelocity(void* character, void*, Velocity* velocity)
{
    auto* result = reinterpret_cast<ReadVelocity>(readVelocityEntry)(character, velocity);
    if (handoff.character == character && handoff.pendingSample)
    {
        handoff.pendingSample = false;
        const float afterDetach = loggingEnabled ? HorizontalSpeed(*velocity) : 0.0f;
        bool replaced = false;
        if (mode == Mode::PreRelease)
            replaced = UseHorizontalSample(*velocity, handoff.beforeDetach);
        else if (mode == Mode::Threshold)
            replaced = RestoreHorizontal(*velocity, handoff.beforeDetach);
        if (!loggingEnabled)
            return result;

        char line[192];
        std::snprintf(line, sizeof(line),
                      "Slingshot input horizontal speed: before release %.2f, after %.2f, used %.2f%s.\r\n",
                      HorizontalSpeed(handoff.beforeDetach), afterDetach, HorizontalSpeed(*velocity),
                      replaced ? " (pre-release sample)" : "");
        Log(line);
    }
    return result;
}

void __fastcall SubmitLaunchVelocity(void* character, void*, const Velocity* velocity)
{
    reinterpret_cast<WriteVelocity>(writeVelocityEntry)(character, velocity);
    if (!loggingEnabled && mode != Mode::Threshold && mode != Mode::GlideCarry)
        return;

    handoff.character = character;
    handoff.submitted = *velocity;
    handoff.submittedAt = loggingEnabled || mode == Mode::Threshold ? GetTickCount64() : 0;
    handoff.pendingGlide = loggingEnabled || mode == Mode::Threshold;
    handoff.traceActive = loggingEnabled;
    handoff.traceSample = false;
    handoff.nextTraceMs = 0;
    handoff.previousOutput = loggingEnabled ? HorizontalSpeed(*velocity) : 0.0f;
    if (loggingEnabled || mode == Mode::GlideCarry)
    {
        const auto* physics = ReadField<const BYTE*>(character, kPhysicsCharacterOffset);
        void* context = physics ? ReadField<void*>(physics, kHavokContextOffset) : nullptr;
        const void* canopy = mode == Mode::GlideCarry ? GetCanopy(static_cast<const BYTE*>(character)) : nullptr;
        AcquireSRWLockExclusive(&physicsTraceLock);
        handoff.launchId = physicsTrace.launchId + 1;
        physicsTrace = {context, handoff.launchId, handoff.submittedAt, handoff.submittedAt, 0,
                        *velocity, true, false, canopy};
        ReleaseSRWLockExclusive(&physicsTraceLock);
        if (mode == Mode::GlideCarry)
            Log(canopy ? "GlideCarry armed for the launched canopy.\r\n" : "GlideCarry found no launched canopy.\r\n");
    }
}

float __fastcall CaptureGlideTimestep(void* clock, void*, bool unscaled)
{
    const float timestep = reinterpret_cast<ReadTimestep>(readTimestepEntry)(clock, unscaled);
    if (ropeEnabled)
    {
        ropeStep = {};
        glideInputCharacter = nullptr;
    }
    if (ropeEnabled || (loggingEnabled && handoff.traceActive))
        glideTimestep = timestep;
    return timestep;
}

void InstallReelGuard(const BYTE* character);

Velocity* __fastcall ReadFirstGlideVelocity(void* character, void*, Velocity* velocity)
{
    auto* result = reinterpret_cast<ReadVelocity>(readVelocityEntry)(character, velocity);
    if (ropeEnabled)
    {
        ropeStep.character = static_cast<const BYTE*>(character);
        ropeStep.velocity = *velocity;
        if (ropeEnabled)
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
        if (!loggingEnabled)
            return result;

        char line[208];
        std::snprintf(line, sizeof(line),
                      "First glide horizontal speed: launch %.2f, observed %.2f, used %.2f. "
                      "Elapsed %llu ms, game timestep %.3f ms%s.\r\n",
                      HorizontalSpeed(handoff.submitted), native, HorizontalSpeed(*velocity), elapsed,
                      glideTimestep * 1000.0, restored ? " (restored)" : "");
        Log(line);
    }
    return result;
}

Velocity* __fastcall ReadIntegratedVelocity(Velocity* direction)
{
    if (handoff.traceSample)
        handoff.traceIntegrated = HorizontalSpeed(*direction);
    return reinterpret_cast<NormalizeVelocity>(normalizeVelocityEntry)(direction);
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
    const auto read = reinterpret_cast<InputAction>(inputActionEntry);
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
    ropeStep.cutRequested = Pressed(read(input, kReelInAction)) || Pressed(read(input, kChuteAction));
    glideInputCharacter = ropeStep.character;
    return forward;
}

const BYTE* __fastcall ReadChuteCommand(void* input, void*, unsigned action)
{
    const auto read = reinterpret_cast<InputAction>(inputActionEntry);
    const auto* chute = read(input, action);
    if (Pressed(chute) || !glideInputCharacter)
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

bool __fastcall MarkManualCut(const BYTE* owner, void*, int reason)
{
    const auto detach = reinterpret_cast<Detach>(detachEntry);
    if (owner != LocalPlayerOwner() || !InParachute(owner))
        return detach(const_cast<BYTE*>(owner), reason);

    AcquireSRWLockExclusive(&ropeLock);
    if (trackedRope.owner == owner && trackedRope.wire && trackedRope.state.length > 0.0f)
        trackedRope.manualCut = true;
    ReleaseSRWLockExclusive(&ropeLock);
    return detach(const_cast<BYTE*>(owner), reason);
}

void __fastcall KeepRopeOutsideAimCone(void* device)
{
    const auto* owner = FindLocalPlayer().owner;
    const bool keep = owner && ((ropeEnabled && InParachute(owner)) || ActiveWingsuit(owner));
    const auto* wire = keep ? FixedPlayerWire(device, owner) : nullptr;
    if (!wire)
    {
        reinterpret_cast<ReleaseWire>(releaseWireEntry)(device);
        return;
    }

    AcquireSRWLockExclusive(&ropeLock);
    const bool first = trackedRope.wire == wire && !trackedRope.reportedAngleRelease;
    if (first)
        trackedRope.reportedAngleRelease = true;
    ReleaseSRWLockExclusive(&ropeLock);
    if (first)
        Log("Parachute rope stayed attached outside the stock grapple cone.\r\n");
}

void __fastcall KeepWireOnFireCompletion(void* device)
{
    const auto* owner = LocalPlayerOwner();
    const auto* wire = owner ? FixedPlayerWire(device, owner) : nullptr;
    if (wire)
    {
        if ((ropeEnabled && InParachute(owner)) || ActiveWingsuit(owner))
        {
            Log("Kept the live traversal wire when the original shot finished.\r\n");
            return;
        }

        const bool reeling = InNativeReel(MovementState(owner));
        AcquireSRWLockExclusive(&ropeLock);
        const bool pending = (reelHandoff.rope.owner == owner && reelHandoff.rope.wire == wire) ||
                             (replayingAnchor && replayingAnchor->owner == owner && replayingAnchor->wire == wire);
        const bool transferred = reeling && transferredReel.owner == owner && transferredReel.wire == wire;
        if (transferred)
            transferredReel = {};
        ReleaseSRWLockExclusive(&ropeLock);
        if (pending || transferred)
        {
            Log("Kept the handoff wire when the original shot finished.\r\n");
            return;
        }
    }

    reinterpret_cast<ReleaseWire>(releaseWireEntry)(device);
}

bool InstallReleaseGuard(DWORD rva, size_t callOffset, LONG64 expected, std::uintptr_t target)
{
    if (rva % alignof(LONG64) != 0 || callOffset > 3 || ReadField<LONG64>(image, rva) != expected)
        return false;

    auto* address = const_cast<BYTE*>(image + rva);
    const auto displacement = static_cast<std::uint32_t>(target - reinterpret_cast<std::uintptr_t>(address + callOffset + 5));
    LONG64 replacement = expected;
    std::memcpy(reinterpret_cast<BYTE*>(&replacement) + callOffset + 1, &displacement, sizeof(displacement));
    DWORD oldProtection;
    if (!VirtualProtect(address, sizeof(LONG64), PAGE_EXECUTE_READWRITE, &oldProtection))
        return false;

    const auto previous = InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(address), replacement, expected);
    if (previous == expected)
        FlushInstructionCache(GetCurrentProcess(), address, sizeof(LONG64));
    DWORD ignored;
    VirtualProtect(address, sizeof(LONG64), oldProtection, &ignored);
    return previous == expected;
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
        reinterpret_cast<ReleaseWire>(releaseWireEntry)(rope.device);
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

    const float dt = reinterpret_cast<ReadTimestep>(readTimestepEntry)(clock + 4, false);
    return dt > 0.0f && dt <= 0.25f ? dt : 0.0f;
}

bool ActiveWingsuit(const BYTE* owner)
{
    if (!wingsuitInstalled)
        return false;
    AcquireSRWLockShared(&wingsuitLock);
    const bool active = wingsuitSession.owner == owner && wingsuitSession.active && !wingsuitSession.suspended;
    ReleaseSRWLockShared(&wingsuitLock);
    return active;
}

bool WingsuitAirState(unsigned state)
{
    constexpr DWORD states[] = {
        0xD964DC, 0xD965C8, 0xD965A4, 0xD96AE4, 0xD968B0, 0xD966D8, 0xD9662C,
        0xD97030, 0xD9683C, 0xD96DCC, 0xD9670C, 0xD96A54, 0xD96E50, 0xD968F0, 0xD96534,
        0xD96E14,
    };
    for (const DWORD address : states)
        if (state && state == ReadField<unsigned>(image, address))
            return true;
    return InNativeReel(state);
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

bool WingKeyDown(void* input, unsigned action, int defaultKey)
{
    const auto read = reinterpret_cast<InputAction>(inputActionEntry);
    const auto phase = WingPhase(read(input, action));
    const auto* devices = ReadField<const void*>(image, kInputSettingsSlotRva);
    const auto begin = ReadField<std::uintptr_t>(devices, 0x16C);
    const auto end = ReadField<std::uintptr_t>(devices, 0x170);
    if (begin && end >= begin && (end - begin) % 8 == 0 && end - begin <= 1024 * 8)
    {
        for (auto entry = begin; entry < end; entry += 8)
            if (ReadField<unsigned>(reinterpret_cast<const void*>(entry), 4) == action)
                return phase == 2 || phase == 3;
    }
    return phase == 2 || phase == 3 || (GetAsyncKeyState(defaultKey) & 0x8000);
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

wingsuit::Contact ProbeWingsuit(const BYTE* owner, Velocity position, Velocity velocity)
{
    using namespace wingsuit;
    const float speed = Speed(velocity);
    auto* world = ReadField<void*>(image, 0xD8FFF4);
    if (!world || !(speed > 1.0f && speed < 160.0f))
        return {};

    using InitCollector = void*(__thiscall*)(void*, void*, void*, void*);
    using CastRay = bool(__thiscall*)(void*, const WingRay*, float, float, WingRayHit*, void*, int, int, void*);
    const auto init = reinterpret_cast<InitCollector>(image + 0x5ACCA0);
    const auto cast = reinterpret_cast<CastRay>(image + 0x5A9A50);
    const auto direction = Scale(velocity, 1.0f / speed);
    const auto side = Velocity{direction.z, 0.0f, -direction.x};
    const float distance = std::min(15.0f, 1.0f + speed * 0.12f);
    const auto candidate = [&](Velocity offset) -> Contact {
        alignas(16) BYTE collector[0xA0]{};
        init(collector, nullptr, nullptr, nullptr);
        const void* vtable = image + 0xAC2E18;
        std::memcpy(collector, &vtable, sizeof(vtable));
        auto* ignoredBody = ReadField<void*>(owner, 0x30C);
        WingRayHit hit;
        const WingRay ray{Add(position, offset), direction};
        if (!cast(world, &ray, 0.0f, distance, &hit, collector, 1, 1, ignoredBody) ||
            !(hit.fraction >= 0.0f && hit.fraction < 1.0f))
            return {};
        const float closing = std::max(0.0f, -Dot(direction, hit.normal));
        return {hit.normal, hit.fraction * distance * closing - 0.45f, true};
    };

    Contact nearest = candidate({0.0f, 0.9f, 0.0f});
    for (const float width : {-0.45f, 0.45f})
    {
        const auto edge = candidate(Add({0.0f, 0.45f, 0.0f}, Scale(side, width)));
        if (edge.hit && (!nearest.hit || edge.clearance < nearest.clearance))
            nearest = edge;
    }
    return nearest;
}

bool UpdateWingsuitPhysics(void* context, BYTE* input, Velocity* output, UpdateCharacterState update)
{
    using namespace wingsuit;
    if (!context || wingsuitObservedContext.load() != context)
        return false;

    const float dt = ReadField<float>(input, 0x88);
    if (!(dt > 0.0f && dt <= 0.125f))
        return false;

    const unsigned before = ReadField<unsigned>(context, 0x10);
    AcquireSRWLockExclusive(&wingsuitLock);
    auto& session = wingsuitSession;
    if (session.context != context || session.suspended)
    {
        ReleaseSRWLockExclusive(&wingsuitLock);
        return false;
    }
    const auto epoch = wingsuitEpoch;
    session.physics.Observe(before, GetCurrentThreadId());
    const bool enabled = session.active && session.commandReady;
    const bool launching = enabled && session.launchWindow > 0.0f && !session.launched && before == 0;
    ReleaseSRWLockExclusive(&wingsuitLock);
    if (!enabled)
        return false;

    const BYTE wantJump = input[0];
    if (launching)
        input[0] = 1;
    update(context, input, output);
    input[0] = wantJump;

    const unsigned after = ReadField<unsigned>(context, 0x10);
    AcquireSRWLockExclusive(&wingsuitLock);
    if (wingsuitEpoch != epoch || session.context != context || !session.active || !session.commandReady ||
        session.suspended)
    {
        ReleaseSRWLockExclusive(&wingsuitLock);
        return true;
    }

    if (launching && after == 1)
    {
        const float speed = std::max(8.0f, HorizontalSpeed(*output));
        *output = {session.facing.x * speed, 12.0f, session.facing.z * speed};
        session.launched = true;
        ReleaseSRWLockExclusive(&wingsuitLock);
        return true;
    }

    if (after == 1 || after == 2 || (after == kFlyingState && session.wire))
    {
        auto incoming = ReadField<Velocity>(input, 0xA0);
        if (session.carry)
        {
            RestoreHorizontal(incoming, session.entryVelocity);
            session.carry = false;
        }
        RopeStep rope{};
        if (session.wire && !session.releaseRope)
            rope = ReelRope(session.rope, Subtract(session.anchor, session.position), incoming, dt,
                            -session.controls.pitch);
        session.releaseRope = session.releaseRope || rope.release;

        auto velocity = StepFlight(session.flight, wingsuitTuning, wingsuitBooster, session.controls,
                                   incoming, session.facing, rope.acceleration, dt);
        const bool impact = ResolveContact(velocity, session.contact, dt);
        if (impact || !std::isfinite(Speed(velocity)))
        {
            session.active = false;
            session.impact = impact;
            session.releaseRope = session.wire != nullptr;
            wingsuitInput.store(nullptr);
        }
        if (std::isfinite(Speed(velocity)))
        {
            if (session.contact.hit)
                session.contact.clearance += dt * std::min(0.0f, Dot(velocity, session.contact.normal));
            session.position = Add(session.position, Scale(velocity, dt));
            *output = velocity;
        }
    }
    else if (session.launchWindow <= 0.0f)
    {
        session.active = false;
        session.releaseRope = session.wire != nullptr;
        wingsuitInput.store(nullptr);
    }
    ReleaseSRWLockExclusive(&wingsuitLock);
    return true;
}

void SuspendWingsuit(bool clearOwner)
{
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
    wingsuitSession.physics = {};
    ReleaseSRWLockExclusive(&wingsuitLock);
}

void __fastcall UpdateWingsuit(void* controller)
{
    using namespace wingsuit;
    nextWingsuitAim.load()(controller);
    const auto current = GetCurrentThreadId();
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
        const bool physicsAttached = InstallCharacterPhysics();
        wingsuitInstalled.store(physicsAttached && wingsuitRequested);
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
        wingsuitInput.store(nullptr);
        wingsuitEligibleInput.store(nullptr);
    }
    session.suspended = false;
    wingsuitObservedContext.store(context);
    const auto observation = session.physics;
    const bool tracking = session.active || session.deployWindow > 0.0f || session.releaseRope || session.impact;
    const bool reportReady = observation.Ready() && !session.reportedReady;
    session.reportedReady = session.reportedReady || reportReady;
    ReleaseSRWLockExclusive(&wingsuitLock);
    if (!observation.Ready())
        return;
    if (reportReady)
    {
        char line[160];
        std::snprintf(line, sizeof(line), "Wingsuit ready at %llu ms. Controller thread %lu, Havok thread %u.\r\n",
                      GetTickCount64(), GetCurrentThreadId(), observation.thread);
        Log(line);
    }

    const bool deploy = WingKeyDown(input, kDeployAction, 'E');
    const bool boost = wingsuitBooster.enabled && WingKeyDown(input, kBoostAction, VK_LSHIFT);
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

    const auto read = reinterpret_cast<InputAction>(inputActionEntry);
    const auto amount = reinterpret_cast<InputAmount>(image + kInputAmountRva);
    const auto axis = [=](unsigned positive, unsigned negative) {
        const auto* pos = read(input, positive);
        const auto* neg = read(input, negative);
        return std::clamp((pos ? amount(pos) : 0.0f) - (neg ? amount(neg) : 0.0f), -1.0f, 1.0f);
    };
    const auto* settings = ReadField<const void*>(image, kInputSettingsSlotRva);
    const bool inverted = settings && ReadField<DWORD>(settings, 0x8C + 0x26 * sizeof(DWORD)) != 0;
    const bool brake = WingKeyDown(input, kBrakeAction, VK_LCONTROL);
    const bool chute = Pressed(read(input, kChuteAction)) || Pressed(read(input, 0x92));
    const bool canopy = InParachute(owner);
    const unsigned state = MovementState(owner);
    const bool eligible = canopy || WingsuitAirState(state);
    wingsuitEligibleInput.store(eligible ? input : nullptr);
    const auto havokState = observation.state;
    auto* device = actions ? ReadField<void*>(actions, 0xD0) : nullptr;
    const auto* fixedWire = device ? FixedPlayerWire(device, owner) : nullptr;
    static thread_local TrackedRope canopyAnchor{};
    if (canopyAnchor.owner != owner || canopyAnchor.device != device ||
        GetTickCount64() - canopyAnchor.startedAt > 650)
        canopyAnchor = {};
    const auto position = ReadField<Velocity>(owner, 0x18C);
    auto facing = ReadField<Velocity>(owner, 0x17C);
    facing.y = 0.0f;
    const float heading = HorizontalSpeed(facing);
    facing = heading > 0.1f && heading < 2.0f ? Scale(facing, 1.0f / heading) : Velocity{0, 0, 1};
    Velocity velocity{};
    reinterpret_cast<ReadVelocity>(readVelocityEntry)(const_cast<BYTE*>(character), &velocity);

    bool cut = false;
    bool released = false;
    bool impact = false;
    bool started = false;
    bool folded = false;
    const Controls controls{axis(kMoveBackwardAction, kMoveForwardAction) * (inverted ? -1.0f : 1.0f),
                            axis(0x21, 0x20), brake, boost};
    AcquireSRWLockExclusive(&wingsuitLock);
    session.commandReady = false;
    const bool deployPressed = deploy && !session.deployHeld;
    const bool brakePressed = brake && !session.brakeHeld;
    session.deployHeld = deploy;
    session.brakeHeld = brake;
    session.controls = controls;
    session.facing = facing;
    session.deployWindow = std::max(0.0f, session.deployWindow - dt);
    session.launchWindow = std::max(0.0f, session.launchWindow - dt);
    session.groundHold = deploy && !session.active && havokState == 0 && actions
                           ? session.groundHold + dt : 0.0f;
    impact = session.impact;
    session.impact = false;
    const bool activeBefore = session.active;

    if (deployPressed && !activeBefore && !chute && eligible)
    {
        cut = canopy;
        session.deployWindow = 0.55f;
        session.entryVelocity = velocity;
        session.carry = true;
    }
    if (!activeBefore && deploy && wingsuitBooster.enabled && session.groundHold >= 0.35f &&
        !session.launchHeld && session.flight.charge >= 0.2f && !canopy && !chute)
    {
        session.launchWindow = 0.55f;
        session.launchHeld = true;
        session.launched = false;
        session.flight.charge = std::max(0.0f, session.flight.charge - 0.18f);
        session.active = true;
    }
    if (!deploy)
        session.launchHeld = false;

    if (chute || (activeBefore && deployPressed) ||
        (activeBefore && !WingsuitAirState(state) && session.launchWindow == 0.0f) ||
        (activeBefore && InNativeReel(state) && !fixedWire))
    {
        session.active = false;
        session.deployWindow = 0.0f;
        session.launchWindow = 0.0f;
    }
    else if (session.deployWindow > 0.0f && !canopy && WingsuitAirState(state) &&
             (havokState == 1 || havokState == 2 || (havokState == kFlyingState && fixedWire)))
    {
        session.active = true;
        session.deployWindow = 0.0f;
    }
    started = !activeBefore && session.active;
    folded = activeBefore && !session.active;
    released = fixedWire && ((session.wire == fixedWire && session.releaseRope) ||
                            (session.active && brakePressed) || (folded && !chute));
    session.releaseRope = false;
    const bool active = session.active;
    if (!active && wingsuitBooster.enabled && !boost)
    {
        session.flight.charge = std::min(1.0f, session.flight.charge + dt / wingsuitBooster.recharge);
        if (session.flight.charge >= 0.2f)
            session.flight.empty = false;
    }
    ReleaseSRWLockExclusive(&wingsuitLock);

    if (cut || started)
        InstallWingsuitGameplayHooks();
    if (cut)
    {
        if (fixedWire)
        {
            const auto* endpoint = ReadField<const void*>(fixedWire, 0x24);
            canopyAnchor = {};
            canopyAnchor.wire = fixedWire;
            canopyAnchor.owner = owner;
            canopyAnchor.device = device;
            canopyAnchor.startedAt = GetTickCount64();
            canopyAnchor.normal = ReadField<Velocity>(endpoint, 0x30);
            canopyAnchor.surface = ReadField<unsigned>(endpoint, 0x40);
            reinterpret_cast<ReadAnchor>(readAnchorEntry)(device, &canopyAnchor.anchor);
        }
        if (!reinterpret_cast<Detach>(detachEntry)(const_cast<BYTE*>(owner), 0))
            canopyAnchor = {};
    }
    if (started && canopyAnchor.wire && !fixedWire && !ReadField<const void*>(device, 0x128))
        ReattachForNativeReel(canopyAnchor);
    if (started || folded || chute)
        canopyAnchor = {};
    if (released && FixedPlayerWire(device, owner) == fixedWire)
        reinterpret_cast<ReleaseWire>(releaseWireEntry)(device);

    const auto* wire = active && !released && device ? FixedPlayerWire(device, owner) : nullptr;
    Velocity anchor{};
    if (wire)
        reinterpret_cast<ReadAnchor>(readAnchorEntry)(device, &anchor);
    const auto contact = active && !canopy ? ProbeWingsuit(owner, position, velocity) : Contact{};

    AcquireSRWLockExclusive(&wingsuitLock);
    if (session.wire != wire || (wire && !SamePoint(session.anchor, anchor)))
        session.rope = {};
    session.wire = wire;
    session.anchor = anchor;
    session.contact = contact;
    session.position = position;
    session.commandReady = session.active;
    wingsuitInput.store(session.active ? input : nullptr);
    ReleaseSRWLockExclusive(&wingsuitLock);

    if (started)
        Log("Wingsuit deployed.\r\n");
    if (folded)
        Log("Wingsuit folded.\r\n");
    if (impact)
        Log("Wingsuit recovered from a solid impact.\r\n");
    if (released)
        Log("Wingsuit released the fixed grapple.\r\n");
}

const BYTE* __fastcall ReadWingsuitAction(void* input, void*, unsigned action, int device)
{
    using NativeAction = const BYTE*(__thiscall*)(void*, unsigned, int);
    const auto native = reinterpret_cast<NativeAction>(image + 0x5828A0);
    const auto* stock = native(input, action, device);
    if (device != -1 || !wingsuitInstalled || GetCurrentThreadId() != wingsuitControllerThread.load())
        return stock;

    if (action == kReelInAction && wingsuitEligibleInput.load() == input &&
        WingPhase(stock) >= 2 && WingKeyDown(input, wingsuit::kDeployAction, 'E'))
        return native(input, 0xFFFF, -1);
    if (wingsuitInput.load() != input)
        return stock;

    if (action == 0x51)
    {
        const auto* mapped = native(input, wingsuit::kGrappleAction, device);
        return WingPhase(mapped) >= 2 ? mapped : stock;
    }
    if (action == 0x0C || action == 0x0F)
    {
        const auto phase = WingPhase(native(input, wingsuit::kGrappleAction, device));
        if (phase >= 2)
            return native(input, 0xFFFF, -1);
    }
    return stock;
}

void InstallWingsuitGameplayHooks()
{
    if (InterlockedExchange(&wingsuitGameplayHooksAttempted, 1))
        return;

    InstallWireReleaseGuards();
    InstallWingsuitPose();
    if (!InstallReleaseGuard(0x584148, 1, static_cast<LONG64>(0xC25DFFFFE752E850ULL),
                             reinterpret_cast<std::uintptr_t>(&ReadWingsuitAction)))
        Log("Wingsuit grapple binding unavailable. Using the stock grapple binding.\r\n");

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
        reinterpret_cast<ReadAnchor>(readAnchorEntry)(device, &anchor);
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
        reinterpret_cast<ReleaseWire>(releaseWireEntry)(device);
    Log("Parachute reel handoff ended without entering a stock reel state.\r\n");
}

Velocity* __fastcall CaptureRopeAnchor(void* device, void*, Velocity* anchor)
{
    auto* result = reinterpret_cast<ReadAnchor>(readAnchorEntry)(device, anchor);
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

Velocity* __fastcall ApplyRopeForce(Velocity* destination, void*, Velocity* temporary, const Velocity* source)
{
    const auto copy = reinterpret_cast<CopyVector>(copyVectorEntry);
    if (!ropeStep.wire)
        return copy(destination, temporary, source);

    RopeStep step{};
    AcquireSRWLockExclusive(&ropeLock);
    if (trackedRope.wire == ropeStep.wire && trackedRope.canopy == ropeStep.canopy)
        step = ReelRope(trackedRope.state, ropeStep.toAnchor, ropeStep.velocity, glideTimestep, ropeStep.pitch);
    ReleaseSRWLockExclusive(&ropeLock);
    if (!step.valid)
        return copy(destination, temporary, source);

    ropeStep.applied = true;
    ropeStep.release = step.release && !ropeStep.cutRequested;
    ropeStep.apex = step.apex;
    // The native integrator divides this force accumulator by 90 before multiplying by dt.
    const Velocity force{90.0f * step.acceleration.x, 90.0f * step.acceleration.y, 90.0f * step.acceleration.z};
    return copy(destination, temporary, &force);
}

Velocity* __fastcall KeepRopeVelocity(Velocity* destination, void*, Velocity* temporary, const Velocity* limited)
{
    const auto copy = reinterpret_cast<CopyVector>(copyVectorEntry);
    // The stock grapple clamps the whole integrated velocity, including the swing's tangent.
    return copy(destination, temporary, ropeStep.applied ? destination : limited);
}

bool __fastcall KeepCanopyDuringReel(void* action, void*, const BYTE* character)
{
    const auto* owner = LocalPlayerOwner();
    if (owner && character == owner + kCharacterInterfaceOffset && ReadField<BYTE>(owner, 0x47C) &&
        GetCanopy(character) && InParachute(owner))
    {
        const auto* actions = ReadField<const void*>(owner, 0x484);
        const auto* device = actions ? ReadField<const void*>(actions, 0xD0) : nullptr;
        // The reel action closes the canopy before taking over character movement.
        if (device && FixedPlayerWire(device, owner))
            return false;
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
    const bool attached = InstallReleaseGuard(0x58FCC0, 2, static_cast<LONG64>(0x8B00034BD9E80000ULL),
        reinterpret_cast<std::uintptr_t>(&TraceCharacterState));
    if (!attached)
        Log("Character physics hook unavailable. Keeping the native character update.\r\n");
    else
        Log("Character physics attached on the native player controller thread.\r\n");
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

void InstallReelGuard(const BYTE* character)
{
    if (InterlockedCompareExchange(&reelGuardAttempted, 0, 0) != 0)
        return;

    const auto* owner = LocalPlayerOwner();
    if (!owner || character != owner + kCharacterInterfaceOffset || !GetCanopy(character) ||
        InterlockedCompareExchange(&reelGuardAttempted, 1, 0) != 0)
    {
        return;
    }

    // Leave the reel vtable untouched until the local player is gliding.
    const bool guarded = SwapSlot(kReelAvailableSlotRva, reinterpret_cast<void*>(&KeepCanopyDuringReel),
                                  image + kReelAvailableRva);
    Log(guarded ? "Canopy reel guard installed on the player glide update.\r\n"
                : "Canopy reel guard could not install its reel callback.\r\n");
    if (guarded)
        InstallReelHandoff();
    InstallWireReleaseGuards();
    if (loggingEnabled && !SwapSlot(kWireVtableRva, reinterpret_cast<void*>(&TraceWireDeletion), image + kDeleteWireRva))
        Log("Native wire deletion diagnostics could not attach.\r\n");
}

void InstallWireReleaseGuards()
{
    if (!wireReleaseGuardsActive.exchange(true))
        Log("Enabled the live grapple release guards.\r\n");
}

void __fastcall DeferCloseRangeRelease(void* device)
{
    const auto* owner = LocalPlayerOwner();
    if (owner && ActiveWingsuit(owner) && FixedPlayerWire(device, owner))
        return;
    if (owner && ropeEnabled && ReadField<BYTE>(owner, 0x47C) && InParachute(owner))
    {
        const auto* character = owner + kCharacterInterfaceOffset;
        const auto* canopy = GetCanopy(character);
        const auto* wire = canopy ? FixedPlayerWire(device, owner) : nullptr;
        AcquireSRWLockExclusive(&ropeLock);
        const bool tracking = wire && trackedRope.wire == wire && trackedRope.canopy == canopy &&
                              trackedRope.state.length > 0.0f;
        const bool firstDeferral = tracking && !trackedRope.deferredRelease;
        if (firstDeferral)
            trackedRope.deferredRelease = true;
        ReleaseSRWLockExclusive(&ropeLock);
        if (firstDeferral)
            Log("Parachute rope passed the native close-range release.\r\n");
        if (tracking)
            return;
    }

    reinterpret_cast<ReleaseWire>(releaseWireEntry)(device);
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

    reinterpret_cast<ReleaseWire>(releaseWireEntry)(step.device);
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

void __fastcall SubmitGlideVelocity(void* character, void*, const Velocity* velocity)
{
    Velocity balanced;
    if (BalancedGlideActive())
    {
        balanced = *velocity;
        LimitFreeGlide(character, balanced);
        velocity = &balanced;
    }
    reinterpret_cast<WriteVelocity>(writeVelocityEntry)(character, velocity);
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

DWORD CallerRva(const void* address)
{
    return static_cast<DWORD>(reinterpret_cast<std::uintptr_t>(address) - reinterpret_cast<std::uintptr_t>(image));
}

bool __fastcall DetachForTraversal(void* owner, void*, int reason)
{
    switch (CallerRva(_ReturnAddress()))
    {
    case 0x181A5D:
        return CaptureBeforeDetach(owner, nullptr, reason);
    case 0x1AB561:
        if (ropeEnabled)
            return MarkManualCut(static_cast<const BYTE*>(owner), nullptr, reason);
    }
    return reinterpret_cast<Detach>(detachEntry)(owner, reason);
}

Velocity* __fastcall ReadTraversalVelocity(void* character, void*, Velocity* velocity)
{
    switch (CallerRva(_ReturnAddress()))
    {
    case 0x181B65:
        return ReadLaunchVelocity(character, nullptr, velocity);
    case 0x1A9A36:
        return ReadFirstGlideVelocity(character, nullptr, velocity);
    }
    return reinterpret_cast<ReadVelocity>(readVelocityEntry)(character, velocity);
}

void __fastcall WriteTraversalVelocity(void* character, void*, const Velocity* velocity)
{
    switch (CallerRva(_ReturnAddress()))
    {
    case 0x181CC9:
        SubmitLaunchVelocity(character, nullptr, velocity);
        return;
    case 0x1AB45A:
        SubmitGlideVelocity(character, nullptr, velocity);
        return;
    }
    reinterpret_cast<WriteVelocity>(writeVelocityEntry)(character, velocity);
}

float __fastcall ReadTraversalTimestep(void* clock, void*, bool unscaled)
{
    if (CallerRva(_ReturnAddress()) == 0x1A9988)
        return CaptureGlideTimestep(clock, nullptr, unscaled);
    return reinterpret_cast<ReadTimestep>(readTimestepEntry)(clock, unscaled);
}

const BYTE* __fastcall ReadTraversalInput(void* input, void*, unsigned action)
{
    if (ropeEnabled)
    {
        switch (CallerRva(_ReturnAddress()))
        {
        case 0x1A9C2A:
            return ReadRopePitch(input, nullptr, action);
        case 0x1AB54F:
            return ReadChuteCommand(input, nullptr, action);
        }
    }
    return reinterpret_cast<InputAction>(inputActionEntry)(input, action);
}

Velocity* __fastcall ReadTraversalAnchor(void* device, void*, Velocity* anchor)
{
    if (CallerRva(_ReturnAddress()) == 0x1AA5DB)
        return CaptureRopeAnchor(device, nullptr, anchor);
    return reinterpret_cast<ReadAnchor>(readAnchorEntry)(device, anchor);
}

Velocity* __fastcall CopyTraversalVector(Velocity* destination, void*, Velocity* temporary, const Velocity* source)
{
    switch (CallerRva(_ReturnAddress()))
    {
    case 0x1AA6E6:
        return ApplyRopeForce(destination, nullptr, temporary, source);
    case 0x1AAB02:
        return KeepRopeVelocity(destination, nullptr, temporary, source);
    }
    return reinterpret_cast<CopyVector>(copyVectorEntry)(destination, temporary, source);
}

Velocity* __fastcall NormalizeTraversalVelocity(Velocity* direction)
{
    if (CallerRva(_ReturnAddress()) == 0x1AAA46)
        return ReadIntegratedVelocity(direction);
    return reinterpret_cast<NormalizeVelocity>(normalizeVelocityEntry)(direction);
}

void __fastcall ReleaseTraversalWire(void* device)
{
    switch (CallerRva(_ReturnAddress()))
    {
    case 0x1C30CA:
        DeferCloseRangeRelease(device);
        return;
    case 0x103B4D:
        if (wireReleaseGuardsActive)
        {
            KeepRopeOutsideAimCone(device);
            return;
        }
        break;
    case 0x21DF77:
        if (wireReleaseGuardsActive)
        {
            KeepWireOnFireCompletion(device);
            return;
        }
        break;
    }
    reinterpret_cast<ReleaseWire>(releaseWireEntry)(device);
}

struct TraversalHook
{
    DWORD rva;
    BYTE expected[9];
    size_t prologue;
    std::uintptr_t redirect;
    std::uintptr_t& original;
    bool enabled;
};

void EncodeJump(BYTE* bytes, std::uintptr_t from, std::uintptr_t to)
{
    const auto displacement = static_cast<std::uint32_t>(to - (from + 5));
    bytes[0] = 0xE9;
    std::memcpy(bytes + 1, &displacement, sizeof(displacement));
}

bool InstallTraversalHooks()
{
    const TraversalHook hooks[]{
        {kDetachRva, {0x55, 0x8B, 0xEC, 0x8B, 0x45, 0x08, 0x53, 0x32}, 6,
            reinterpret_cast<std::uintptr_t>(&DetachForTraversal), detachEntry, true},
        {kReadVelocityRva, {0x55, 0x8B, 0xEC, 0x8B, 0x89, 0x40, 0x01, 0x00, 0x00}, 9,
            reinterpret_cast<std::uintptr_t>(&ReadTraversalVelocity), readVelocityEntry, true},
        {kWriteVelocityRva, {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x4C, 0x8B, 0x45}, 6,
            reinterpret_cast<std::uintptr_t>(&WriteTraversalVelocity), writeVelocityEntry, true},
        {kReadTimestepRva, {0x55, 0x8B, 0xEC, 0x80, 0x7D, 0x08, 0x00, 0x75}, 7,
            reinterpret_cast<std::uintptr_t>(&ReadTraversalTimestep), readTimestepEntry, true},
        {kInputActionRva, {0x55, 0x8B, 0xEC, 0x8B, 0x45, 0x08, 0x6A, 0xFF}, 6,
            reinterpret_cast<std::uintptr_t>(&ReadTraversalInput), inputActionEntry, ropeEnabled},
        {kReadAnchorRva, {0x55, 0x8B, 0xEC, 0x0F, 0x57, 0xC0, 0x57, 0x8B}, 6,
            reinterpret_cast<std::uintptr_t>(&ReadTraversalAnchor), readAnchorEntry, ropeEnabled},
        {kCopyVectorRva, {0x55, 0x8B, 0xEC, 0x8B, 0x45, 0x0C, 0xD9, 0x00}, 6,
            reinterpret_cast<std::uintptr_t>(&CopyTraversalVector), copyVectorEntry, ropeEnabled},
        {kNormalizeVelocityRva, {0x8B, 0xC1, 0xF3, 0x0F, 0x10, 0x50, 0x04, 0xF3}, 7,
            reinterpret_cast<std::uintptr_t>(&NormalizeTraversalVelocity), normalizeVelocityEntry, loggingEnabled},
        {kReleaseWireRva, {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x18, 0x56, 0x8B}, 6,
            reinterpret_cast<std::uintptr_t>(&ReleaseTraversalWire), releaseWireEntry, ropeEnabled || wingsuitRequested},
    };

    constexpr size_t stride = 16;
    constexpr size_t size = std::size(hooks) * stride;
    for (const auto& hook : hooks)
    {
        hook.original = reinterpret_cast<std::uintptr_t>(image + hook.rva);
        if (hook.enabled && (hook.rva % alignof(LONG64) ||
            std::memcmp(image + hook.rva, hook.expected, (std::max)(hook.prologue, sizeof(LONG64))) != 0))
        {
            char line[120];
            std::snprintf(line, sizeof(line), "Traversal entry 0x%08lX did not match the stock executable.\r\n", hook.rva);
            Log(line);
            return false;
        }
    }

    auto* trampolines = static_cast<BYTE*>(VirtualAlloc(nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!trampolines)
        return false;
    for (size_t i = 0; i < std::size(hooks); ++i)
    {
        const auto& hook = hooks[i];
        auto* stub = trampolines + i * stride;
        std::memcpy(stub, hook.expected, hook.prologue);
        auto* jump = stub + hook.prologue;
        EncodeJump(jump, reinterpret_cast<std::uintptr_t>(jump), hook.original + hook.prologue);
    }

    DWORD ignored;
    if (!VirtualProtect(trampolines, size, PAGE_EXECUTE_READ, &ignored))
    {
        VirtualFree(trampolines, 0, MEM_RELEASE);
        return false;
    }
    FlushInstructionCache(GetCurrentProcess(), trampolines, size);
    struct Redirect
    {
        DWORD protection;
        LONG64 expected;
        LONG64 replacement;
        bool installed;
    };
    Redirect redirects[std::size(hooks)]{};
    bool ready = true;
    for (size_t i = 0; i < std::size(hooks); ++i)
    {
        const auto& hook = hooks[i];
        if (!hook.enabled)
            continue;
        auto& redirect = redirects[i];
        auto* address = const_cast<BYTE*>(image + hook.rva);
        if (!VirtualProtect(address, sizeof(LONG64), PAGE_EXECUTE_READWRITE, &redirect.protection))
        {
            ready = false;
            break;
        }
        BYTE patch[sizeof(LONG64)];
        std::memcpy(patch, hook.expected, sizeof(patch));
        EncodeJump(patch, hook.original, hook.redirect);
        std::memcpy(&redirect.expected, hook.expected, sizeof(redirect.expected));
        std::memcpy(&redirect.replacement, patch, sizeof(redirect.replacement));
    }

    bool published = false;
    if (ready)
    {
        for (size_t i = 0; i < std::size(hooks); ++i)
        {
            const auto& hook = hooks[i];
            if (!hook.enabled)
                continue;
            auto& redirect = redirects[i];
            auto* address = reinterpret_cast<volatile LONG64*>(const_cast<BYTE*>(image + hook.rva));
            hook.original = reinterpret_cast<std::uintptr_t>(trampolines + i * stride);
            if (InterlockedCompareExchange64(address, redirect.replacement, redirect.expected) != redirect.expected)
            {
                ready = false;
                break;
            }
            redirect.installed = true;
            published = true;
        }
    }

    for (size_t i = std::size(hooks); i-- > 0;)
    {
        const auto& redirect = redirects[i];
        if (!redirect.protection)
            continue;
        auto* address = const_cast<BYTE*>(image + hooks[i].rva);
        if (redirect.installed && !ready)
            InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(address), redirect.expected,
                                         redirect.replacement);
        if (redirect.installed)
            FlushInstructionCache(GetCurrentProcess(), address, sizeof(LONG64));
        VirtualProtect(address, sizeof(LONG64), redirect.protection, &ignored);
    }
    if (!published)
        VirtualFree(trampolines, 0, MEM_RELEASE);
    return ready;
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

    return (mode != Mode::GlideCarry && !ropeEnabled) ||
           (ReadField<const BYTE*>(image, kCanopyCloseSlotRva) == image + kCanopyCloseRva &&
            ReadField<const BYTE*>(image, kCanopyCloseSlotRva + sizeof(void*)) == image + kCanopyCloseNowRva);
}

bool Install()
{
    if (!InstallTraversalHooks())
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

extern "C" __declspec(dllexport) void __cdecl InitializeASI()
{
    if (InterlockedExchange(&initialized, 1) != 0)
        return;

    LoadSettings();
    if (mode == Mode::Native && !loggingEnabled && !ropeEnabled && !wingsuitRequested)
        return;
    image = reinterpret_cast<const BYTE*>(GetModuleHandleW(nullptr));
    if (!image || !SupportedImage())
    {
        Log("JC2 Parachute Momentum Fix: unsupported executable or overlapping patch.\r\n");
        return;
    }

    Log(ropeEnabled ? "Parachute rope grappling is enabled.\r\n" : "Parachute rope grappling is disabled.\r\n");
    Log(BalancedGlideActive() ? "Balanced free glide is enabled.\r\n" : "Balanced free glide is disabled.\r\n");
    const bool installed = Install();
    Log(installed ? "JC2 Parachute Momentum Fix " JC2_FIX_VERSION " hooks installed.\r\n"
                  : "JC2 Parachute Momentum Fix: unable to change code protection.\r\n");
    if (installed && (wingsuitRequested || mode == Mode::GlideCarry || loggingEnabled))
        WatchForLocalPlayer();
}
