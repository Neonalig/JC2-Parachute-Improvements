#pragma once

#include "JC2Traversal.h"
#include "JC2Handlers.h"
#include "JC2GameplayCall.h"

#include <intrin.h>
#include <string>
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
constexpr std::size_t kThrusterBlock = 0x98;
constexpr DWORD kThrusterAssignRva = 0x27BD60;
// DefinitionFind calls whose result the game passes straight to the canopy rebuild: player setup, the
// parachute change event and save load. The change event never updates kPlayerActiveParachute.
constexpr DWORD kCanopyFindSites[]{0x1BEF50, 0x306F52, 0x311471};
constexpr DWORD kChangeEventFindSite = 0x306F52;
constexpr std::size_t kDefinitionOwner = 0x104;
constexpr std::size_t kCanopyThrusters = 0x6C;
constexpr std::size_t kCanopyModel = 0x70;
constexpr std::size_t kDefinitionModel = 0x08;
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
using ThrusterAssign = void*(__thiscall*)(void*, const void*);

std::atomic<bool> skinThrusters{true};
jc2::GameplayCalls canopyFindCalls;
std::atomic<unsigned> canopyGeneration{};

enum class ThrusterAction
{
    None,
    Add,
    Remove
};

/// Chooses how to rebuild the canopy for the active parachute.
/// <remarks>A parachute that ships its own thrusters is never changed.</remarks>
ThrusterAction PlanThrusters(bool wanted, bool activeHasThrusters, bool canopyHasThrusters, bool restoreSkin = false)
{
    if (activeHasThrusters)
        return ThrusterAction::None;
    if (wanted && restoreSkin)
        return ThrusterAction::Add;
    if (wanted == canopyHasThrusters)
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

/// Reports whether a definition the game is about to apply should take the installed thrusters.
bool NeedsThrusters(bool wanted, const BYTE* definition)
{
    return wanted && !ReadField<BYTE>(definition, kThrusterFlag);
}

/// Copies the thruster block of one definition into another through the game's own assignment.
/// <remarks>Deep copy: the target owns its strings and frees them through the native destructor.</remarks>
void LendThrusters(BYTE* definition, const BYTE* lender)
{
    definition[kThrusterFlag] = lender[kThrusterFlag];
    reinterpret_cast<ThrusterAssign>(image + kThrusterAssignRva)(definition + kThrusterBlock, lender + kThrusterBlock);
}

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
    const void* owner;
    unsigned generation;
    unsigned shownId;
    bool wanted;
    bool settled;
    bool hasThrusters;
    std::string model;

    bool NeedsRefresh(const void* current, const void* character, unsigned revision, unsigned id) const
    {
        return !settled || canopy != current || owner != character || generation != revision || shownId != id;
    }

    bool Matches(bool enabled, bool installed, std::string_view currentModel) const
    {
        return wanted == enabled && hasThrusters == installed && model == currentModel;
    }
};

ThrusterSync thrusterSync{};

void LogThrusterApply(const char* event, unsigned shownId, unsigned lenderId)
{
    if (!LoggingEnabled())
        return;
    char line[160];
    std::snprintf(line, sizeof(line), "%s: parachute %08X, thrusters from %08X.\r\n", event, shownId, lenderId);
    Log(line);
}

/// Thruster parachute to lend from, or null when the setting, the DLC or the Black Market item rules it out.
const BYTE* WantedLender(const BYTE* player)
{
    const auto* lender = FindThrusterDefinition(player + kPlayerDefinitions);
    return skinThrusters && lender && ThrustersUnlocked(player + kPlayerMarket) ? lender : nullptr;
}

/// Replaces the definition lookups that feed the canopy rebuild, adding the thrusters to the chosen skin.
bool __fastcall FindCanopyDefinition(const BYTE* definitions, void*, unsigned id, BYTE* definition)
{
    const jc2::HandlerScope handler("ParachuteMomentumFix::FindCanopyDefinition");
    if (!canopyFindCalls.Next<DefinitionFind>(_ReturnAddress())(definitions, id, definition))
        return false;
    if (!canopyFindCalls.Active())
        return true;
    // Save load can skip CanopyApply after a successful lookup, even on a reused canopy.
    if (_ReturnAddress() != image + kChangeEventFindSite + 5)
        ++canopyGeneration;
    auto* player = const_cast<BYTE*>(definitions - kPlayerDefinitions);
    // The change event leaves the active parachute stale, so the death save and the reload rebuild the old skin.
    if (_ReturnAddress() == image + kChangeEventFindSite + 5 && ReadField<unsigned>(player, kPlayerActiveParachute) != id)
    {
        if (LoggingEnabled())
        {
            char line[128];
            std::snprintf(line, sizeof(line), "Stored parachute %08X as the active parachute, was %08X.\r\n", id,
                          ReadField<unsigned>(player, kPlayerActiveParachute));
            Log(line);
        }
        std::memcpy(player + kPlayerActiveParachute, &id, sizeof(id));
    }
    const auto* lender = WantedLender(player);
    if (NeedsThrusters(lender != nullptr, definition))
    {
        LendThrusters(definition, lender);
        LogThrusterApply("Added thrusters to the parachute the game is applying", id, ReadField<unsigned>(lender, 0));
    }
    return true;
}

/// Rebuilds the folded canopy so the shown skin carries the installed thrusters, or drops them when unwanted.
/// <remarks>
/// Controller thread only. Runs on foot, never under an open canopy. Covers what the canopy lookups cannot: a canopy
/// built before the hook attached, and the setting or the Black Market item changing while the canopy stays.
/// </remarks>
void SyncSkinThrusters()
{
    const jc2::HandlerScope handler("ParachuteMomentumFix::SyncSkinThrusters");
    static bool findAttempted;
    if (!findAttempted)
    {
        findAttempted = true;
        Log(canopyFindCalls.Resume(const_cast<BYTE*>(image), kCanopyFindSites, kDefinitionFindRva, &FindCanopyDefinition)
                ? "Thrusters With Skins attached to the canopy definition lookups.\r\n"
                : "Thrusters With Skins could not attach to the canopy definition lookups.\r\n");
    }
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

    const auto shownId = ReadField<unsigned>(player, kPlayerActiveParachute);
    const auto generation = canopyGeneration.load();
    const bool refresh = thrusterSync.NeedsRefresh(canopy, owner, generation, shownId);
    const bool canopyHasThrusters = ReadField<const void*>(canopy, kCanopyThrusters) != nullptr;
    const auto* lender = WantedLender(player);
    const bool wanted = lender != nullptr;
    const auto currentModel = NativeString(canopy + kCanopyModel);
    if (!refresh && thrusterSync.Matches(wanted, canopyHasThrusters, currentModel))
        return;
    if (LoggingEnabled() && (refresh || thrusterSync.wanted != wanted))
    {
        const auto* installed = FindThrusterDefinition(player + kPlayerDefinitions);
        char line[192];
        std::snprintf(line, sizeof(line), "Thrusters With Skins: setting %u, thruster parachute %s, market item %s, "
                      "selected parachute %08X, generation %u.\r\n", static_cast<unsigned>(skinThrusters.load()),
                      installed ? "installed" : "missing",
                      installed && ThrustersUnlocked(player + kPlayerMarket) ? "unlocked" : "locked or missing", shownId, generation);
        Log(line);
    }
    NativeDefinition shown;
    if (!reinterpret_cast<DefinitionFind>(image + kDefinitionFindRva)(player + kPlayerDefinitions, shownId,
                                                                        shown.data()))
    {
        LogThrusterApply("Thrusters With Skins found no definition for the shown parachute", shownId, 0);
        return;
    }
    const auto model = NativeString(shown.data() + kDefinitionModel);
    if (model.empty())
        return;
    const bool mismatch = model != currentModel;
    thrusterSync = {thrusterSync.nextCheck, canopy, owner, generation, shownId, wanted, true,
                    canopyHasThrusters, std::string(currentModel)};
    const auto action = PlanThrusters(wanted, ReadField<BYTE>(shown.data(), kThrusterFlag) != 0,
                                      canopyHasThrusters, refresh || mismatch);
    if (action == ThrusterAction::None)
        return;

    const auto lenderId = lender ? ReadField<unsigned>(lender, 0) : 0;
    std::memcpy(shown.data() + kDefinitionOwner, &owner, sizeof(owner));
    if (action == ThrusterAction::Add)
        LendThrusters(shown.data(), lender);
    reinterpret_cast<CanopyApply>(image + kCanopyApplyRva)(canopy, shown.data());
    const bool applied = ReadField<const void*>(canopy, kCanopyThrusters) != nullptr;
    thrusterSync.hasThrusters = applied;
    thrusterSync.model = NativeString(canopy + kCanopyModel);
    if (model != thrusterSync.model)
        LogThrusterApply("The canopy model still differs from the selected skin", shownId, lenderId);
    else if (applied != (action == ThrusterAction::Add))
        LogThrusterApply("The canopy rebuild left the thrusters unchanged", shownId, lenderId);
    else if (action == ThrusterAction::Add && canopyHasThrusters)
        LogThrusterApply(mismatch ? "Restored the selected canopy model" : "Reapplied the selected skin with thrusters",
                         shownId, lenderId);
    else
        LogThrusterApply(action == ThrusterAction::Add ? "Added thrusters to the shown parachute"
                                                       : "Removed borrowed thrusters from the shown parachute",
                         shownId, lenderId);
}
}
