#pragma once

#include "JC2Traversal.h"
#include "JC2GameplayCall.h"
#include "JC2Handlers.h"

namespace
{

constexpr DWORD kAimBlockedSites[]{0x1C267B};
constexpr DWORD kAimBlockedRva = 0x2EE160;
constexpr DWORD kAimCancelSites[]{0x1C294F};
constexpr DWORD kSetAimModeRva = 0x18E060;
constexpr DWORD kWireAttachedRva = 0x416300;
constexpr DWORD kCameraManagerSlotRva = 0xD900F8;
using AimBlocked = bool(__thiscall*)(const BYTE*);
using SetAimMode = void(__thiscall*)(void*, BYTE*, unsigned);

std::atomic<bool> parachuteFineAim{};
jc2::GameplayCalls aimBlockedCalls;
jc2::GameplayCalls aimCancelCalls;
unsigned keptAimMode;

/// Checks the stock fine aim update around both patched calls.
/// <remarks>Skips the patched displacements so an installed hook still matches.</remarks>
bool FineAimSupported(const BYTE* base)
{
    constexpr BYTE press[]{0x6A, 9, 0xE8, 0xD4, 0x1A, 0x3C, 0, 0x8A, 0x40, 3, 0x24, 7, 0x3C, 2, 0x0F, 0x85, 0xC5, 0, 0, 0,
                           0x8B, 0xCE, 0xE8};
    constexpr BYTE pressTail[]{0x84, 0xC0, 0x0F, 0x85, 0xB6};
    constexpr BYTE cancel[]{0x8B, 0xCE, 0xE8, 0xD1, 0x39, 0x25, 0x00, 0x84, 0xC0, 0x75, 0x16, 0x8B, 0xCE, 0xE8, 0xF6,
                            0xD2, 0x1A, 0x00, 0x84, 0xC0, 0x75, 0x0B, 0x8B, 0xCE, 0xE8, 0x3B, 0xD6, 0x09, 0x00, 0x84,
                            0xC0, 0x74, 0x0B, 0x8B, 0x4D, 0xFC, 0x6A, 0x00, 0x56, 0xE8};
    return !std::memcmp(base + 0x1C2665, press, sizeof(press)) &&
           !std::memcmp(base + 0x1C2680, pressTail, sizeof(pressTail)) &&
           !std::memcmp(base + 0x1C2928, cancel, sizeof(cancel)) && base[0x1C2954] == 0x5B;
}

bool ParachuteAimAllowed(const BYTE* character)
{
    return parachuteFineAim && character && character == LocalPlayerOwner() && InParachute(character) &&
           !reinterpret_cast<AimBlocked>(image + kWireAttachedRva)(character);
}

void LogAimCamera(const char* event, unsigned aimMode)
{
    if (!LoggingEnabled())
        return;
    unsigned slotIndex = 0xFFFFFFFF;
    const void* fovFilter = nullptr;
    float fov = 0.0f;
    __try
    {
        const auto* manager = ReadField<const BYTE*>(image, kCameraManagerSlotRva);
        if (manager)
        {
            slotIndex = ReadField<unsigned>(manager, 0x10);
            const auto* slot = manager + 0x18C + slotIndex * 0xA8;
            fovFilter = ReadField<const void*>(slot, 0x94);
            fov = ReadField<float>(slot, 0x70);
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        slotIndex = 0xFFFFFFFE;
    }
    char line[192];
    std::snprintf(line, sizeof(line), "%s: aim mode %u, camera slot %d, combat FOV filter %s, FOV %.3f.\r\n",
                  event, aimMode, static_cast<int>(slotIndex), fovFilter ? "present" : "missing", fov);
    Log(line);
}

/// Replaces the aim-capable state check that rejects the parachute when Fine Aim is pressed.
bool __fastcall CheckAimBlocked(const BYTE* character, void*)
{
    const jc2::HandlerScope handler("ParachuteMomentumFix::CheckAimBlocked");
    const bool blocked = reinterpret_cast<AimBlocked>(image + kAimBlockedRva)(character);
    if (!blocked || !aimBlockedCalls.Active() || !ParachuteAimAllowed(character))
        return blocked;
    const auto* manager = ReadField<const BYTE*>(image, kPlayerManagerSlotRva);
    const auto* player = manager ? ReadField<const BYTE*>(manager, 0x3570) : nullptr;
    LogAimCamera("Allowed fine aim under the parachute", player ? ReadField<unsigned>(player, 0x300) : 0);
    return false;
}

/// Replaces the end-of-update cancel that drops fine aim in parachute and airborne states.
void __fastcall CancelAim(void* tracker, void*, BYTE* character, unsigned aimMode)
{
    const jc2::HandlerScope handler("ParachuteMomentumFix::CancelAim");
    if (aimCancelCalls.Active() && ParachuteAimAllowed(character))
    {
        const auto current = ReadField<unsigned>(tracker, 0x10);
        if (current != keptAimMode)
        {
            keptAimMode = current;
            LogAimCamera("Parachute fine aim mode changed", current);
        }
        return;
    }
    keptAimMode = 0;
    reinterpret_cast<SetAimMode>(image + kSetAimModeRva)(tracker, character, aimMode);
}

/// Attaches or restores the two fine aim calls to match Parachute Fine Aim.
/// <remarks>Controller thread only. Retries only after the setting changes.</remarks>
void SyncFineAim()
{
    static bool attempted;
    static bool attemptedValue;
    const bool wanted = parachuteFineAim.load();
    if (attempted && attemptedValue == wanted)
        return;
    attempted = true;
    attemptedValue = wanted;
    auto* base = const_cast<BYTE*>(image);
    if (!wanted)
    {
        const bool blockedRestored = !aimBlockedCalls.Active() ||
            aimBlockedCalls.Suspend(base, kAimBlockedSites, kAimBlockedRva, &CheckAimBlocked);
        const bool cancelRestored = !aimCancelCalls.Active() ||
            aimCancelCalls.Suspend(base, kAimCancelSites, kSetAimModeRva, &CancelAim);
        keptAimMode = 0;
        Log(blockedRestored && cancelRestored ? "Parachute Fine Aim is off. Stock fine aim checks restored.\r\n"
                                              : "Parachute Fine Aim could not restore every stock call.\r\n");
        return;
    }
    if (!FineAimSupported(image))
    {
        Log("Parachute Fine Aim found unexpected code in the fine aim update. Another mod may patch it.\r\n");
        return;
    }
    if (!aimBlockedCalls.Resume(base, kAimBlockedSites, kAimBlockedRva, &CheckAimBlocked))
    {
        Log("Parachute Fine Aim could not attach the aim state check.\r\n");
        return;
    }
    if (!aimCancelCalls.Resume(base, kAimCancelSites, kSetAimModeRva, &CancelAim))
    {
        aimBlockedCalls.Suspend(base, kAimBlockedSites, kAimBlockedRva, &CheckAimBlocked);
        Log("Parachute Fine Aim could not attach the aim cancel. Both calls restored.\r\n");
        return;
    }
    Log("Parachute Fine Aim attached to the native fine aim update.\r\n");
}
}
