#pragma once

#include "JC2Traversal.h"
#include "JC2Handlers.h"

#include <string_view>

namespace
{

constexpr DWORD kCanopyApplyRva = 0x276860;
constexpr DWORD kDefinitionInitRva = 0x1ACFC0;
constexpr DWORD kDefinitionFreeRva = 0x1097A0;
constexpr DWORD kDefinitionFindRva = 0x107560;
constexpr DWORD kAnimatedCanopyVtableRva = 0xAB4224;
constexpr std::size_t kDefinitionSize = 0x108;
constexpr std::size_t kThrusterFlag = 0x94;
constexpr std::size_t kThrusterEnd = 0x104;
constexpr std::size_t kDefinitionOwner = 0x104;
constexpr std::size_t kCanopyThrusters = 0x6C;
constexpr std::size_t kPlayerDefinitions = 0x674;
constexpr std::size_t kPlayerActiveParachute = 0x2BC;
constexpr std::size_t kPlayerMarket = 0x3BC;
constexpr std::size_t kMarketItemSize = 0x140;
constexpr std::size_t kMarketItemUnlocked = 0x18;
constexpr std::size_t kMarketItemImage = 0x98;
constexpr ULONGLONG kThrusterSyncMs = 500;
using CanopyApply = void(__thiscall*)(void*, const void*);
using DefinitionInit = void(__thiscall*)(void*);
using DefinitionFind = bool(__thiscall*)(const void*, unsigned, void*);

std::atomic<bool> skinThrusters{true};

enum class ThrusterAction
{
    None,
    Add,
    Remove
};

/// Chooses how to rebuild the canopy for the active parachute.
/// <remarks>A parachute that ships its own thrusters is never changed.</remarks>
ThrusterAction PlanThrusters(bool wanted, bool activeHasThrusters, bool canopyHasThrusters)
{
    if (activeHasThrusters || wanted == canopyHasThrusters)
        return ThrusterAction::None;
    return wanted ? ThrusterAction::Add : ThrusterAction::Remove;
}

/// Reads a 32-bit MSVC std::string as used by JustCause2.exe.
std::string_view NativeString(const BYTE* field)
{
    const auto size = ReadField<std::uint32_t>(field, 0x14);
    const auto capacity = ReadField<std::uint32_t>(field, 0x18);
    const char* text = capacity >= 16 ? ReadField<const char*>(field, 4) : reinterpret_cast<const char*>(field + 4);
    return text ? std::string_view(text, size) : std::string_view();
}

bool SameText(std::string_view left, std::string_view right)
{
    return left.size() == right.size() && _strnicmp(left.data(), right.data(), left.size()) == 0;
}

/// Returns the first parachute definition that carries thrusters.
/// <remarks>The list holds every installed parachute, including DLC packs, in 0x108-byte entries.</remarks>
const BYTE* FindThrusterDefinition(const BYTE* definitions)
{
    const auto* begin = ReadField<const BYTE*>(definitions, 0xC);
    const auto* end = ReadField<const BYTE*>(definitions, 0x10);
    if (!begin || end < begin)
        return nullptr;
    for (const auto* entry = begin; entry + kDefinitionSize <= end; entry += kDefinitionSize)
        if (ReadField<BYTE>(entry, kThrusterFlag))
            return entry;
    return nullptr;
}

/// Reports whether the Black Market lists the Thrusters item as unlocked.
/// <remarks>Searches both market lists for the stock bm_parathrust.dds preview.</remarks>
bool ThrustersUnlocked(const BYTE* market)
{
    for (std::size_t mode = 0; mode < 2; ++mode)
    {
        const auto* list = market + 0x30 + mode * 0x10;
        const auto* begin = ReadField<const BYTE*>(list, 4);
        const auto* end = ReadField<const BYTE*>(list, 8);
        if (!begin || end < begin)
            continue;
        for (const auto* item = begin; item + kMarketItemSize <= end; item += kMarketItemSize)
            if (SameText(NativeString(item + kMarketItemImage), "bm_parathrust.dds"))
                return ReadField<BYTE>(item, kMarketItemUnlocked) != 0;
    }
    return false;
}

/// Lends the thruster block of one definition to another for a single canopy rebuild.
/// <remarks>
/// The copy is shallow: the borrowed strings stay owned by the lending entry, so Return must run before the
/// borrowing definition is destroyed.
/// </remarks>
class LoanedThrusters
{
    BYTE* target;
    BYTE saved[kThrusterEnd - kThrusterFlag];

public:
    LoanedThrusters(BYTE* definition, const BYTE* lender) : target(definition)
    {
        std::memcpy(saved, target + kThrusterFlag, sizeof(saved));
        std::memcpy(target + kThrusterFlag, lender + kThrusterFlag, sizeof(saved));
    }

    LoanedThrusters(const LoanedThrusters&) = delete;
    LoanedThrusters& operator=(const LoanedThrusters&) = delete;

    ~LoanedThrusters()
    {
        std::memcpy(target + kThrusterFlag, saved, sizeof(saved));
    }
};

/// Native parachute definition on the stack, built and destroyed through the game's own functions.
class NativeDefinition
{
    alignas(8) BYTE storage[kDefinitionSize]{};

public:
    NativeDefinition() { reinterpret_cast<DefinitionInit>(image + kDefinitionInitRva)(storage); }
    ~NativeDefinition() { reinterpret_cast<DefinitionInit>(image + kDefinitionFreeRva)(storage); }
    NativeDefinition(const NativeDefinition&) = delete;
    NativeDefinition& operator=(const NativeDefinition&) = delete;
    BYTE* data() { return storage; }
};

struct ThrusterSync
{
    ULONGLONG nextCheck;
    const void* canopy;
    unsigned activeId;
    bool canopyHasThrusters;
    bool wanted;
    bool settled;
};

ThrusterSync thrusterSync{};

void LogThrusterApply(const char* event, unsigned activeId, unsigned lenderId)
{
    if (!LoggingEnabled())
        return;
    char line[160];
    std::snprintf(line, sizeof(line), "%s: parachute %08X, thrusters from %08X.\r\n", event, activeId, lenderId);
    Log(line);
}

/// Rebuilds the folded canopy so the active skin carries the installed thrusters.
/// <remarks>
/// Controller thread only. Runs on foot, never under an open canopy. A save stores only the active parachute,
/// so the thrusters are added again after every load.
/// </remarks>
void SyncSkinThrusters()
{
    const jc2::HandlerScope handler("ParachuteMomentumFix::SyncSkinThrusters");
    const auto now = GetTickCount64();
    if (now < thrusterSync.nextCheck)
        return;
    thrusterSync.nextCheck = now + kThrusterSyncMs;

    const auto* manager = ReadField<const BYTE*>(image, kPlayerManagerSlotRva);
    auto* player = manager ? ReadField<BYTE*>(manager, 0x3570) : nullptr;
    const auto* owner = LocalPlayerOwner();
    if (!player || !owner || ReadField<const BYTE*>(player, 0x48) != owner || InParachute(owner))
        return;
    const auto* actions = ReadField<const BYTE*>(owner, 0x484);
    auto* canopy = actions ? ReadField<BYTE*>(actions, 0xCC) : nullptr;
    if (!canopy || ReadField<const BYTE*>(canopy, 0) != image + kAnimatedCanopyVtableRva)
        return;

    const auto activeId = ReadField<unsigned>(player, kPlayerActiveParachute);
    const bool canopyHasThrusters = ReadField<const void*>(canopy, kCanopyThrusters) != nullptr;
    const auto* lender = FindThrusterDefinition(player + kPlayerDefinitions);
    const bool unlocked = lender && ThrustersUnlocked(player + kPlayerMarket);
    const bool wanted = skinThrusters && unlocked;
    if (LoggingEnabled() && (!thrusterSync.settled || thrusterSync.wanted != wanted))
    {
        char line[160];
        std::snprintf(line, sizeof(line), "Thrusters With Skins: setting %u, thruster parachute %s, market item %s.\r\n",
                      static_cast<unsigned>(skinThrusters.load()), lender ? "installed" : "missing",
                      unlocked ? "unlocked" : "locked or missing");
        Log(line);
    }
    if (thrusterSync.settled && thrusterSync.canopy == canopy && thrusterSync.activeId == activeId &&
        thrusterSync.canopyHasThrusters == canopyHasThrusters && thrusterSync.wanted == wanted)
        return;
    thrusterSync = {thrusterSync.nextCheck, canopy, activeId, canopyHasThrusters, wanted, true};

    NativeDefinition active;
    if (!reinterpret_cast<DefinitionFind>(image + kDefinitionFindRva)(player + kPlayerDefinitions, activeId,
                                                                        active.data()))
    {
        LogThrusterApply("Thrusters With Skins found no definition for the active parachute", activeId, 0);
        return;
    }
    const auto action = PlanThrusters(wanted, ReadField<BYTE>(active.data(), kThrusterFlag) != 0, canopyHasThrusters);
    if (action == ThrusterAction::None)
        return;

    const auto lenderId = lender ? ReadField<unsigned>(lender, 0) : 0;
    std::memcpy(active.data() + kDefinitionOwner, &owner, sizeof(owner));
    const auto apply = reinterpret_cast<CanopyApply>(image + kCanopyApplyRva);
    if (action == ThrusterAction::Add)
    {
        const LoanedThrusters loan(active.data(), lender);
        apply(canopy, active.data());
    }
    else
    {
        apply(canopy, active.data());
    }
    thrusterSync.canopyHasThrusters = ReadField<const void*>(canopy, kCanopyThrusters) != nullptr;
    if (thrusterSync.canopyHasThrusters != (action == ThrusterAction::Add))
        LogThrusterApply("The canopy rebuild left the thrusters unchanged", activeId, lenderId);
    else
        LogThrusterApply(action == ThrusterAction::Add ? "Added thrusters to the active parachute"
                                                       : "Removed borrowed thrusters from the active parachute",
                         activeId, lenderId);
}
}
