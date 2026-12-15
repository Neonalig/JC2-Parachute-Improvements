#pragma once

#include "Velocity.h"

#include <Windows.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <initializer_list>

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
constexpr DWORD kCanopyGlideSlotRva = 0xAC24C4;
constexpr DWORD kCanopyGlideRva = 0x1A9950;
constexpr DWORD kReleaseWireRva = 0x3504B0;
constexpr DWORD kReelAvailableSlotRva = 0xAC7844;
constexpr DWORD kReelAvailableRva = 0x1C2DF0;
constexpr DWORD kPlayerAimSlotRva = 0xA4CD68;
constexpr DWORD kPlayerAimRva = 0x1DF870;
constexpr DWORD kParachuteMovementRva = 0x36FC30;
constexpr DWORD kStateTokenRva = 0x3F5240;
constexpr DWORD kReelStartStateRva = 0xD96A5C;
constexpr DWORD kReelFlightStateRva = 0xD967C4;
constexpr DWORD kReelToStuntStateRva = 0xD96660;
constexpr DWORD kAttachWorldAnchorRva = 0x138470;
constexpr DWORD kDeleteWireRva = 0x16B250;
constexpr DWORD kInputActionRva = 0x584140;
constexpr DWORD kInputAmountRva = 0x380730;
constexpr DWORD kInputSettingsSlotRva = 0xD96074;
constexpr DWORD kGameClockSlotRva = 0xD8FD24;
constexpr unsigned kChuteAction = 0x47;
constexpr unsigned kReelInAction = 0x52;
constexpr BYTE kPressed = 2;
constexpr DWORD kWallMovementRva = 0x3EBC20;
constexpr DWORD kPlayerManagerSlotRva = 0xD8FB24;
constexpr DWORD kPlayerVtableRva = 0xAB881C;
constexpr DWORD kDeviceVtableRva = 0xABA968;
constexpr DWORD kWireVtableRva = 0xABA9C8;
constexpr std::uintptr_t kEndpointSize = 0x5C;
using ReadVelocity = Velocity*(__thiscall*)(void*, Velocity*);
using WriteVelocity = void(__thiscall*)(void*, const Velocity*);
using ReadTimestep = float(__thiscall*)(void*, bool);
using HavokStep = void(__thiscall*)(void*, void*, BYTE*, Velocity*);
using CanopyGlide = void(__thiscall*)(void*, const void*, void*);
using ReadAnchor = Velocity*(__thiscall*)(void*, Velocity*);
using ReleaseWire = void(__thiscall*)(void*);
using ReelAvailable = bool(__thiscall*)(void*, const BYTE*);
using PlayerAim = void(__thiscall*)(void*);
using InMovementState = bool(__thiscall*)(const void*);
using StateToken = const unsigned*(__thiscall*)(const void*, unsigned);
using CharacterEvent = bool(__thiscall*)(const void*, const void*, unsigned);
using AttachWorldAnchor = void(__thiscall*)(void*, const Velocity*, const Velocity*, unsigned,
                                            const void*, const void*, const void*, const void*);
using InputAction = const BYTE*(__thiscall*)(void*, unsigned);

const BYTE* image;
HANDLE logFile = INVALID_HANDLE_VALUE;
volatile LONG initialized;
bool loggingEnabled;

template <typename Type>
Type ReadField(const void* object, size_t offset)
{
    Type value;
    std::memcpy(&value, static_cast<const BYTE*>(object) + offset, sizeof(value));
    return value;
}

struct LocalPlayer
{
    const BYTE* owner;
    const void* device;
};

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

inline bool Pressed(const BYTE* action)
{
    return action && (ReadField<BYTE>(action, 3) & 7) == kPressed;
}

bool InParachute(const BYTE* owner)
{
    return owner && ReadField<const void*>(owner, 0x48C) &&
           reinterpret_cast<InMovementState>(image + kParachuteMovementRva)(owner);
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

struct FixedAnchor
{
    const void* wire;
    Velocity anchor;
    Velocity normal;
    unsigned surface;
    const BYTE* owner;
    void* device;
    ULONGLONG startedAt;
};

const BYTE* ReattachForNativeReel(const FixedAnchor& rope)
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

void* LocalInput(const BYTE* owner)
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


bool GameFilePath(wchar_t (&path)[MAX_PATH], const wchar_t* basename)
{
    const DWORD length = GetModuleFileNameW(nullptr, path, ARRAYSIZE(path));
    if (length == 0 || length >= ARRAYSIZE(path))
        return false;
    auto* separator = std::wcsrchr(path, L'\\');
    return separator && wcscpy_s(separator + 1, ARRAYSIZE(path) - (separator + 1 - path), basename) == 0;
}

void OpenLog(const wchar_t* basename)
{
    wchar_t path[MAX_PATH];
    if (loggingEnabled && GameFilePath(path, basename))
        logFile = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
}
}
