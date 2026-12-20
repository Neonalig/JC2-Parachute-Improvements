#include "FlightHooks.h"
#include "FineAim.h"

namespace
{
constexpr BYTE kPress[]{0x6A, 9, 0xE8, 0xD4, 0x1A, 0x3C, 0, 0x8A, 0x40, 3, 0x24, 7, 0x3C, 2, 0x0F, 0x85, 0xC5, 0, 0, 0,
                        0x8B, 0xCE, 0xE8, 0xE0, 0xBA, 0x12, 0x00, 0x84, 0xC0, 0x0F, 0x85, 0xB6};
constexpr BYTE kCancel[]{0x8B, 0xCE, 0xE8, 0xD1, 0x39, 0x25, 0x00, 0x84, 0xC0, 0x75, 0x16, 0x8B, 0xCE, 0xE8, 0xF6,
                         0xD2, 0x1A, 0x00, 0x84, 0xC0, 0x75, 0x0B, 0x8B, 0xCE, 0xE8, 0x3B, 0xD6, 0x09, 0x00, 0x84,
                         0xC0, 0x74, 0x0B, 0x8B, 0x4D, 0xFC, 0x6A, 0x00, 0x56, 0xE8, 0x0C, 0xB7, 0xFC, 0xFF, 0x5B};

DWORD Target(const BYTE* fixture, DWORD site)
{
    return reinterpret_cast<DWORD>(fixture + site + 5) + ReadField<DWORD>(fixture, site + 1);
}

bool Stock(const BYTE* fixture)
{
    return Target(fixture, kAimBlockedSites[0]) == reinterpret_cast<DWORD>(fixture + kAimBlockedRva) &&
           Target(fixture, kAimCancelSites[0]) == reinterpret_cast<DWORD>(fixture + kSetAimModeRva);
}

bool Hooked(const BYTE* fixture)
{
    return aimBlockedCalls.Active() && aimCancelCalls.Active() &&
           Target(fixture, kAimBlockedSites[0]) == reinterpret_cast<DWORD>(&CheckAimBlocked) &&
           Target(fixture, kAimCancelSites[0]) == reinterpret_cast<DWORD>(&CancelAim);
}

bool CheckLifecycle(BYTE* fixture)
{
    std::memcpy(fixture + 0x1C2665, kPress, sizeof(kPress));
    std::memcpy(fixture + 0x1C2928, kCancel, sizeof(kCancel));
    if (!Stock(fixture))
        return false;

    // Off is the default and leaves the stock calls alone.
    SyncFineAim();
    if (!Stock(fixture) || aimBlockedCalls.Active())
        return false;

    for (int cycle = 0; cycle < 2; ++cycle)
    {
        parachuteFineAim = true;
        SyncFineAim();
        if (!Hooked(fixture))
            return false;
        parachuteFineAim = false;
        SyncFineAim();
        if (!Stock(fixture) || aimBlockedCalls.Active() || aimCancelCalls.Active())
            return false;
    }

    // A call another mod hooked first is chained and restored when turned off.
    auto& cancel = *reinterpret_cast<DWORD*>(fixture + kAimCancelSites[0] + 1);
    cancel += 0x10;
    parachuteFineAim = true;
    SyncFineAim();
    if (!Hooked(fixture) ||
        aimCancelCalls.Next<SetAimMode>(fixture + kAimCancelSites[0] + 5) !=
            reinterpret_cast<SetAimMode>(fixture + kSetAimModeRva + 0x10))
        return false;
    parachuteFineAim = false;
    SyncFineAim();
    if (Target(fixture, kAimCancelSites[0]) != reinterpret_cast<DWORD>(fixture + kSetAimModeRva + 0x10))
        return false;
    cancel -= 0x10;

    // A cancel site that is not a call rolls back the attached state check.
    fixture[kAimCancelSites[0]] = 0x90;
    parachuteFineAim = true;
    SyncFineAim();
    const bool rolledBack = !aimBlockedCalls.Active() && !aimCancelCalls.Active() &&
        Target(fixture, kAimBlockedSites[0]) == reinterpret_cast<DWORD>(fixture + kAimBlockedRva);
    fixture[kAimCancelSites[0]] = 0xE8;
    return rolledBack;
}
}

int main()
{
    auto* fixture = static_cast<BYTE*>(VirtualAlloc(nullptr, kImageSize, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    if (!fixture)
        return 1;
    image = fixture;
    const bool ok = CheckLifecycle(fixture);
    VirtualFree(fixture, 0, MEM_RELEASE);
    if (!ok)
        std::fputs("Parachute Fine Aim patch lifecycle failed.\n", stderr);
    return ok ? 0 : 1;
}
