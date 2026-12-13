#include "Momentum.h"

#include <Windows.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>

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
constexpr DWORD kStepCharacterPhysicsRva = 0x58F960;
constexpr DWORD kGetAnimationStateRva = 0x4DF200;
constexpr DWORD kCharacterPhysicsInputOffset = 0x270;
constexpr DWORD kAnimatedParachuteVtableRva = 0xAB4224;
constexpr DWORD kOpenParachuteStateRvas[] = {0xD95E90, 0xD95E8C, 0xD95940};
constexpr DWORD kFlyingState = 4;

using Detach = bool(__thiscall*)(void*, int);
using ReadVelocity = Velocity*(__thiscall*)(void*, Velocity*);
using WriteVelocity = void(__thiscall*)(void*, const Velocity*);
using ReadTimestep = float(__thiscall*)(void*, bool);
using NormalizeVelocity = Velocity*(__thiscall*)(Velocity*);
using UpdateCharacterState = void(__thiscall*)(void*, const BYTE*, Velocity*);
using StepCharacterPhysics = void(__thiscall*)(void*, const BYTE*, float);
using GetAnimationState = const DWORD*(__thiscall*)(void*);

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
    ULONGLONG startedAt;
    ULONGLONG commandAt;
    ULONGLONG nextSampleMs;
    Velocity command;
    bool commandPending;
    bool sawParachute;
};

SRWLOCK physicsTraceLock = SRWLOCK_INIT;
PhysicsTrace physicsTrace{};
const BYTE* image;
HANDLE logFile = INVALID_HANDLE_VALUE;
volatile LONG initialized;
Mode mode = Mode::PreRelease;
bool loggingEnabled;
thread_local Handoff handoff{};
thread_local float glideTimestep;
thread_local bool parachutePhysicsStep;
thread_local DWORD canopyState;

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

    wchar_t value[32];
    GetPrivateProfileStringW(L"Momentum", L"Mode", L"PreRelease", value, ARRAYSIZE(value), path);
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
    else if (_wcsicmp(value, L"GlideCarry") == 0)
    {
        mode = Mode::GlideCarry;
        Log("Momentum mode: GlideCarry.\r\n");
    }
    else if (_wcsicmp(value, L"Threshold") == 0)
    {
        mode = Mode::Threshold;
        Log("Momentum mode: Threshold.\r\n");
    }
    else
    {
        if (_wcsicmp(value, L"PreRelease") != 0)
            Log("Unrecognized momentum mode.\r\n");
        Log("Momentum mode: PreRelease.\r\n");
    }
}

template <typename Type>
Type ReadField(const void* object, size_t offset)
{
    Type value;
    std::memcpy(&value, static_cast<const BYTE*>(object) + offset, sizeof(value));
    return value;
}

DWORD GetCanopyState(const BYTE* character)
{
    const auto* owner = character - kCharacterInterfaceOffset;
    const auto* actions = ReadField<const BYTE*>(owner, 0x484);
    const auto* parachute = actions ? ReadField<const BYTE*>(actions, 0xCC) : nullptr;
    if (!parachute || ReadField<const BYTE*>(parachute, 0) != image + kAnimatedParachuteVtableRva)
        return 0;

    const auto* model = ReadField<const BYTE*>(parachute, 0x5C);
    auto* animation = model ? ReadField<void*>(model, 0x54) : nullptr;
    if (!animation || !ReadField<const void*>(animation, 0x30))
        return 0;

    return *reinterpret_cast<GetAnimationState>(image + kGetAnimationStateRva)(animation);
}

void __fastcall StepParachutePhysics(void* physics, void*, const BYTE* input, float timestep)
{
    const auto step = reinterpret_cast<StepCharacterPhysics>(image + kStepCharacterPhysicsRva);
    if (mode != Mode::GlideCarry)
    {
        step(physics, input, timestep);
        return;
    }

    const auto* character = input - kCharacterPhysicsInputOffset;
    const void* context = ReadField<const void*>(physics, kHavokContextOffset);
    AcquireSRWLockShared(&physicsTraceLock);
    const bool tracked = context && context == physicsTrace.context;
    const ULONGLONG startedAt = physicsTrace.startedAt;
    ReleaseSRWLockShared(&physicsTraceLock);

    const bool previousStep = parachutePhysicsStep;
    const DWORD previousCanopy = canopyState;
    parachutePhysicsStep = false;
    canopyState = tracked ? GetCanopyState(character) : 0;
    if (canopyState)
    {
        for (const DWORD rva : kOpenParachuteStateRvas)
        {
            if (canopyState == ReadField<DWORD>(image, rva))
            {
                parachutePhysicsStep = true;
                break;
            }
        }
    }

    if (tracked)
    {
        AcquireSRWLockExclusive(&physicsTraceLock);
        if (physicsTrace.context == context && physicsTrace.startedAt == startedAt)
        {
            if (parachutePhysicsStep)
                physicsTrace.sawParachute = true;
            else if (physicsTrace.sawParachute)
                physicsTrace = {};
        }
        ReleaseSRWLockExclusive(&physicsTraceLock);
    }

    step(physics, input, timestep);
    canopyState = previousCanopy;
    parachutePhysicsStep = previousStep;
}

void __fastcall TraceCharacterState(void* context, void*, BYTE* input, Velocity* output)
{
    const auto update = reinterpret_cast<UpdateCharacterState>(image + kUpdateCharacterStateRva);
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
    const ULONGLONG now = GetTickCount64();
    const ULONGLONG elapsed = now - trace.startedAt;
    const bool sample = loggingEnabled && elapsed <= kTraceWindowMs;
    if (context != trace.context || (!sample && !parachutePhysicsStep))
    {
        update(context, input, output);
        return;
    }

    const DWORD before = ReadField<DWORD>(context, 0x10);
    const BYTE fly = ReadField<BYTE>(input, 0x40);
    const auto requested = ReadField<Velocity>(input, 0x10);
    const auto incoming = ReadField<Velocity>(input, 0xA0);
    Velocity used = requested;
    const ULONGLONG commandAge = now - trace.commandAt;
    const bool carried = parachutePhysicsStep && before == kFlyingState && fly &&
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
    if (physicsTrace.context == context && physicsTrace.startedAt == trace.startedAt)
        physicsTrace.nextSampleMs = elapsed + kTraceIntervalMs;
    ReleaseSRWLockExclusive(&physicsTraceLock);

    char line[320];
    std::snprintf(line, sizeof(line),
                  "Havok +%llu ms (step %.3f ms): state %lu->%lu, fly %u, parachute %u (%08lx), "
                  "last glide command %.2f (%llu ms old), requested %.2f, incoming %.2f, "
                  "used %.2f, written %.2f%s.\r\n",
                  elapsed, ReadField<float>(input, 0x88) * 1000.0, before, after,
                  static_cast<unsigned>(fly), static_cast<unsigned>(parachutePhysicsStep), canopyState,
                  HorizontalSpeed(trace.command), commandAge,
                  HorizontalSpeed(requested), HorizontalSpeed(incoming), HorizontalSpeed(used),
                  HorizontalSpeed(*output), carried ? " (kept incoming glide)" : "");
    Log(line);
}

bool __fastcall CaptureBeforeDetach(void* owner, void*, int reason)
{
    if (!loggingEnabled && (mode == Mode::Native || mode == Mode::GlideCarry))
        return reinterpret_cast<Detach>(image + kDetachRva)(owner, reason);

    auto* character = static_cast<BYTE*>(owner) + kCharacterInterfaceOffset;
    handoff = {};
    handoff.character = character;
    reinterpret_cast<ReadVelocity>(image + kReadVelocityRva)(character, &handoff.beforeDetach);
    handoff.pendingSample = true;
    return reinterpret_cast<Detach>(image + kDetachRva)(owner, reason);
}

Velocity* __fastcall ReadLaunchVelocity(void* character, void*, Velocity* velocity)
{
    auto* result = reinterpret_cast<ReadVelocity>(image + kReadVelocityRva)(character, velocity);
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
    reinterpret_cast<WriteVelocity>(image + kWriteVelocityRva)(character, velocity);
    if (!loggingEnabled && mode != Mode::Threshold && mode != Mode::GlideCarry)
        return;

    handoff.character = character;
    handoff.submitted = *velocity;
    handoff.submittedAt = GetTickCount64();
    handoff.pendingGlide = loggingEnabled || mode == Mode::Threshold;
    handoff.traceActive = loggingEnabled || mode == Mode::GlideCarry;
    handoff.traceSample = false;
    handoff.nextTraceMs = 0;
    handoff.previousOutput = loggingEnabled ? HorizontalSpeed(*velocity) : 0.0f;
    if (handoff.traceActive)
    {
        const auto* physics = ReadField<const BYTE*>(character, kPhysicsCharacterOffset);
        void* context = physics ? ReadField<void*>(physics, kHavokContextOffset) : nullptr;
        AcquireSRWLockExclusive(&physicsTraceLock);
        physicsTrace = {context, handoff.submittedAt, handoff.submittedAt, 0, *velocity, true, false};
        ReleaseSRWLockExclusive(&physicsTraceLock);
    }
}

float __fastcall CaptureGlideTimestep(void* clock, void*, bool unscaled)
{
    const float timestep = reinterpret_cast<ReadTimestep>(image + kReadTimestepRva)(clock, unscaled);
    if (loggingEnabled && handoff.traceActive)
        glideTimestep = timestep;
    return timestep;
}

Velocity* __fastcall ReadFirstGlideVelocity(void* character, void*, Velocity* velocity)
{
    auto* result = reinterpret_cast<ReadVelocity>(image + kReadVelocityRva)(character, velocity);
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
    return reinterpret_cast<NormalizeVelocity>(image + kNormalizeVelocityRva)(direction);
}

void __fastcall SubmitGlideVelocity(void* character, void*, const Velocity* velocity)
{
    reinterpret_cast<WriteVelocity>(image + kWriteVelocityRva)(character, velocity);
    if (handoff.character != character || (!handoff.traceActive && mode != Mode::GlideCarry))
        return;

    const ULONGLONG commandAt = GetTickCount64();
    AcquireSRWLockExclusive(&physicsTraceLock);
    if (physicsTrace.startedAt == handoff.submittedAt)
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

struct CallPatch
{
    DWORD startRva;
    size_t callOffset;
    BYTE expected[22];
    std::uintptr_t replacement;
};

const CallPatch patches[] = {
    {0x181A54, 4, {0x6A, 0x00, 0x8B, 0xCE, 0xE8, 0x13, 0x8C, 0x1B, 0x00, 0x8B, 0xCE,
                   0xE8, 0x1C, 0xDF, 0x04, 0x00, 0x8B, 0x80, 0xCC, 0x00, 0x00, 0x00},
     reinterpret_cast<std::uintptr_t>(&CaptureBeforeDetach)},
    {0x181B51, 15, {0x8D, 0x4D, 0xE4, 0x51, 0x8D, 0x8E, 0xF0, 0x00, 0x00, 0x00, 0xF3,
                    0x0F, 0x11, 0x40, 0x28, 0xE8, 0x6B, 0xF0, 0x31, 0x00, 0xF3, 0x0F},
     reinterpret_cast<std::uintptr_t>(&ReadLaunchVelocity)},
    {0x181CB6, 14, {0xF3, 0x0F, 0x11, 0x08, 0xF3, 0x0F, 0x11, 0x40, 0x04, 0xF3, 0x0F,
                    0x11, 0x50, 0x08, 0xE8, 0xD7, 0x62, 0x2E, 0x00, 0xC7, 0x86, 0x74},
     reinterpret_cast<std::uintptr_t>(&SubmitLaunchVelocity)},
    {0x1A9978, 11, {0x6A, 0x00, 0x83, 0xC1, 0x04, 0x89, 0x85, 0x2C, 0xFE, 0xFF, 0xFF,
                    0xE8, 0x08, 0x9D, 0xF2, 0xFF, 0xD9, 0x9D, 0xBC, 0xFE, 0xFF, 0xFF},
     reinterpret_cast<std::uintptr_t>(&CaptureGlideTimestep)},
    {0x1A9A24, 13, {0x8D, 0x95, 0x88, 0xFE, 0xFF, 0xFF, 0x8D, 0x8F, 0xF0, 0x00, 0x00,
                    0x00, 0x52, 0xE8, 0x9A, 0x71, 0x2F, 0x00, 0x0F, 0x57, 0xC0, 0x8B},
     reinterpret_cast<std::uintptr_t>(&ReadFirstGlideVelocity)},
    {0x1AAA33, 14, {0x66, 0x0F, 0xD6, 0x85, 0xD4, 0xFE, 0xFF, 0xFF, 0x89, 0x85, 0xDC,
                    0xFE, 0xFF, 0xFF, 0xE8, 0x9A, 0xD4, 0xEB, 0xFF, 0x85, 0xDB, 0x0F},
     reinterpret_cast<std::uintptr_t>(&ReadIntegratedVelocity)},
    {0x1AB446, 15, {0x8D, 0x85, 0xA0, 0xFE, 0xFF, 0xFF, 0x8D, 0x9F, 0xF0, 0x00, 0x00,
                    0x00, 0x50, 0x8B, 0xCB, 0xE8, 0x46, 0xCB, 0x2B, 0x00, 0x8B, 0xB5},
     reinterpret_cast<std::uintptr_t>(&SubmitGlideVelocity)},
    {0x58FCB1, 17, {0x8D, 0x45, 0xB0, 0x50, 0x8D, 0x8D, 0xE0, 0xFE, 0xFF, 0xFF, 0x51,
                    0x8B, 0x8E, 0x84, 0x00, 0x00, 0x00, 0xE8, 0xD9, 0x4B, 0x03, 0x00},
     reinterpret_cast<std::uintptr_t>(&TraceCharacterState)},
    {0x4672CC, 14, {0x40, 0x01, 0x00, 0x00, 0xD9, 0x1C, 0x24, 0x8D, 0x86, 0x70, 0x02,
                    0x00, 0x00, 0x50, 0xE8, 0x81, 0x86, 0x12, 0x00, 0xD9, 0x45, 0x08},
     reinterpret_cast<std::uintptr_t>(&StepParachutePhysics)},
    {0x490BAD, 14, {0x40, 0x01, 0x00, 0x00, 0xD9, 0x1C, 0x24, 0x8D, 0x86, 0x70, 0x02,
                    0x00, 0x00, 0x50, 0xE8, 0xA0, 0xED, 0x0F, 0x00, 0x8B, 0x7D, 0x0C},
     reinterpret_cast<std::uintptr_t>(&StepParachutePhysics)},
    {0x4DDB5D, 14, {0x40, 0x01, 0x00, 0x00, 0xD9, 0x1C, 0x24, 0x8D, 0x86, 0x70, 0x02,
                    0x00, 0x00, 0x50, 0xE8, 0xF0, 0x1D, 0x0B, 0x00, 0xD9, 0x45, 0x08},
     reinterpret_cast<std::uintptr_t>(&StepParachutePhysics)},
};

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

    for (const auto& patch : patches)
    {
        if (std::memcmp(image + patch.startRva, patch.expected, sizeof(patch.expected)) != 0)
            return false;
    }
    return true;
}

bool Install()
{
    struct CodeRegion
    {
        BYTE* start;
        SIZE_T size;
        DWORD oldProtection;
    };
    CodeRegion regions[] = {
        {const_cast<BYTE*>(image + 0x181000), 0x1000, 0},
        {const_cast<BYTE*>(image + 0x1A9000), 0x3000, 0},
        {const_cast<BYTE*>(image + 0x58F000), 0x1000, 0},
        {const_cast<BYTE*>(image + 0x467000), 0x1000, 0},
        {const_cast<BYTE*>(image + 0x490000), 0x1000, 0},
        {const_cast<BYTE*>(image + 0x4DD000), 0x1000, 0},
    };

    for (auto& region : regions)
    {
        if (!VirtualProtect(region.start, region.size, PAGE_EXECUTE_READWRITE, &region.oldProtection))
        {
            for (const auto& opened : regions)
            {
                DWORD ignored;
                if (opened.oldProtection)
                    VirtualProtect(opened.start, opened.size, opened.oldProtection, &ignored);
            }
            return false;
        }
    }

    for (const auto& patch : patches)
    {
        auto* call = const_cast<BYTE*>(image + patch.startRva + patch.callOffset);
        const auto displacement = static_cast<std::uint32_t>(
            patch.replacement - reinterpret_cast<std::uintptr_t>(call + 5));
        std::memcpy(call + 1, &displacement, sizeof(displacement));
    }

    for (const auto& region : regions)
    {
        FlushInstructionCache(GetCurrentProcess(), region.start, region.size);
        DWORD ignored;
        VirtualProtect(region.start, region.size, region.oldProtection, &ignored);
    }
    return true;
}
}

extern "C" __declspec(dllexport) void __cdecl InitializeASI()
{
    if (InterlockedExchange(&initialized, 1) != 0)
        return;

    LoadSettings();
    image = reinterpret_cast<const BYTE*>(GetModuleHandleW(nullptr));
    if (!image || !SupportedImage())
    {
        Log("JC2 Parachute Momentum Fix: unsupported executable or overlapping patch.\r\n");
        return;
    }

    Log(Install() ? "JC2 Parachute Momentum Fix 0.2.6 preview: hooks installed.\r\n"
                  : "JC2 Parachute Momentum Fix: unable to change code protection.\r\n");
}
