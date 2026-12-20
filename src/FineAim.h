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
// RVA each fine aim hook forwards to: the stock function, or another mod's hook found at the call.
DWORD nextAimBlocked = kAimBlockedRva;
DWORD nextSetAimMode = kSetAimModeRva;

/// Points a call hook at the RVA its site calls now, so a hook another mod placed first keeps running.
void ChainAimCall(DWORD site, DWORD stock, const void* hook, DWORD& next)
{
    if (image[site] != 0xE8)
        return;
    const DWORD target = site + 5 + ReadField<DWORD>(image, site + 1);
    if (image + target == hook)
        return;
    if (target != stock && target != next)
    {
        char line[128];
        std::snprintf(line, sizeof(line), "Fine aim call 0x%06lX already calls %p instead of the stock function. "
                      "Chained to it.\r\n", 0x400000 + site, static_cast<const void*>(image + target));
        Log(line);
    }
    next = target;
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
    const bool blocked = reinterpret_cast<AimBlocked>(image + nextAimBlocked)(character);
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
    reinterpret_cast<SetAimMode>(image + nextSetAimMode)(tracker, character, aimMode);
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
            aimBlockedCalls.Suspend(base, kAimBlockedSites, nextAimBlocked, &CheckAimBlocked);
        const bool cancelRestored = !aimCancelCalls.Active() ||
            aimCancelCalls.Suspend(base, kAimCancelSites, nextSetAimMode, &CancelAim);
        keptAimMode = 0;
        Log(blockedRestored && cancelRestored ? "Parachute Fine Aim is off. Stock fine aim checks restored.\r\n"
                                              : "Parachute Fine Aim could not restore every stock call.\r\n");
        return;
    }
    ChainAimCall(kAimBlockedSites[0], kAimBlockedRva, reinterpret_cast<const void*>(&CheckAimBlocked), nextAimBlocked);
    ChainAimCall(kAimCancelSites[0], kSetAimModeRva, reinterpret_cast<const void*>(&CancelAim), nextSetAimMode);
    if (!aimBlockedCalls.Resume(base, kAimBlockedSites, nextAimBlocked, &CheckAimBlocked))
    {
        Log("Parachute Fine Aim could not attach the aim state check.\r\n");
        return;
    }
    if (!aimCancelCalls.Resume(base, kAimCancelSites, nextSetAimMode, &CancelAim))
    {
        aimBlockedCalls.Suspend(base, kAimBlockedSites, nextAimBlocked, &CheckAimBlocked);
        Log("Parachute Fine Aim could not attach the aim cancel. Both calls restored.\r\n");
        return;
    }
    Log("Parachute Fine Aim attached to the native fine aim update.\r\n");
}
}
