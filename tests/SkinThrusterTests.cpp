#include "SkinThrusters.h"

#include <cstdio>
#include <vector>

namespace
{
int failures;

void Expect(bool condition, const char* message)
{
    if (!condition)
    {
        ++failures;
        std::fprintf(stderr, "FAIL: %s\n", message);
    }
}

template <typename Type>
void Write(BYTE* object, std::size_t offset, Type value)
{
    std::memcpy(object + offset, &value, sizeof(value));
}

/// Fills a 32-bit MSVC std::string, inline below 16 characters and on the heap above.
void WriteString(BYTE* field, const char* text)
{
    const auto size = static_cast<std::uint32_t>(std::strlen(text));
    if (size < 16)
    {
        std::memcpy(field + 4, text, size + 1);
        Write<std::uint32_t>(field, 0x18, 15);
    }
    else
    {
        Write(field, 4, text);
        Write<std::uint32_t>(field, 0x18, size);
    }
    Write<std::uint32_t>(field, 0x14, size);
}

void CheckPlan()
{
    Expect(PlanThrusters(true, false, false) == ThrusterAction::Add, "a skin gains owned thrusters");
    Expect(PlanThrusters(false, false, true) == ThrusterAction::Remove, "a skin drops borrowed thrusters");
    Expect(PlanThrusters(true, false, true) == ThrusterAction::None, "a skin keeps applied thrusters");
    Expect(PlanThrusters(false, false, false) == ThrusterAction::None, "a plain skin stays plain");
    Expect(PlanThrusters(false, true, true) == ThrusterAction::None, "the thruster parachute is never rebuilt");
    Expect(PlanThrusters(true, true, true) == ThrusterAction::None, "the thruster parachute keeps its own thrusters");
}

void CheckStrings()
{
    BYTE inline_[0x1C]{};
    BYTE heap[0x1C]{};
    WriteString(inline_, "short.dds");
    WriteString(heap, "bm_parathrust.dds");
    Expect(NativeString(inline_) == "short.dds", "inline native string");
    Expect(NativeString(heap) == "bm_parathrust.dds", "heap native string");
    Expect(SameText("BM_ParaThrust.DDS", "bm_parathrust.dds"), "image names ignore case");
    Expect(!SameText("bm_paraskin1.dds", "bm_parathrust.dds"), "skins are not thrusters");
}

void CheckDefinitions()
{
    std::vector<BYTE> entries(kDefinitionSize * 3);
    for (unsigned i = 0; i < 3; ++i)
        Write<unsigned>(entries.data() + i * kDefinitionSize, 0, 100 + i);
    BYTE list[0x14]{};
    Write(list, 0xC, entries.data());
    Write(list, 0x10, entries.data() + entries.size());
    Expect(FindThrusterDefinition(list) == nullptr, "no thruster parachute installed");
    entries[2 * kDefinitionSize + kThrusterFlag] = 1;
    const auto* found = FindThrusterDefinition(list);
    Expect(found && ReadField<unsigned>(found, 0) == 102, "finds the thruster parachute");
    Write(list, 0xC, static_cast<BYTE*>(nullptr));
    Expect(FindThrusterDefinition(list) == nullptr, "empty definition list");
}

void CheckMarket()
{
    std::vector<BYTE> weapons(kMarketItemSize * 2);
    std::vector<BYTE> vehicles(kMarketItemSize);
    WriteString(weapons.data() + kMarketItemImage, "bm_paraskin1.dds");
    WriteString(weapons.data() + kMarketItemSize + kMarketItemImage, "bm_parathrust.dds");
    WriteString(vehicles.data() + kMarketItemImage, "bm_hover.dds");
    BYTE market[0x50]{};
    Write(market, 0x34, weapons.data());
    Write(market, 0x38, weapons.data() + weapons.size());
    Write(market, 0x44, vehicles.data());
    Write(market, 0x48, vehicles.data() + vehicles.size());
    Expect(!ThrustersUnlocked(market), "locked thrusters are not lent");
    weapons[kMarketItemSize + kMarketItemUnlocked] = 1;
    Expect(ThrustersUnlocked(market), "unlocked thrusters in the first list");

    std::swap(weapons, vehicles);
    Write(market, 0x34, weapons.data());
    Write(market, 0x38, weapons.data() + weapons.size());
    Write(market, 0x44, vehicles.data());
    Write(market, 0x48, vehicles.data() + vehicles.size());
    Expect(ThrustersUnlocked(market), "unlocked thrusters in the second list");
}

void CheckLoan()
{
    BYTE skin[kDefinitionSize]{};
    BYTE thrusters[kDefinitionSize]{};
    for (std::size_t i = 0; i < kDefinitionSize; ++i)
    {
        skin[i] = static_cast<BYTE>(i);
        thrusters[i] = static_cast<BYTE>(0xFF - i);
    }
    thrusters[kThrusterFlag] = 1;
    skin[kThrusterFlag] = 0;
    BYTE before[kDefinitionSize];
    std::memcpy(before, skin, sizeof(skin));
    {
        const LoanedThrusters loan(skin, thrusters);
        Expect(skin[kThrusterFlag] == 1, "the loan sets the thruster flag");
        Expect(!std::memcmp(skin + kThrusterFlag, thrusters + kThrusterFlag, kThrusterEnd - kThrusterFlag),
               "the loan copies the thruster block");
        Expect(!std::memcmp(skin, before, kThrusterFlag), "the loan keeps the canopy model and animations");
        Expect(!std::memcmp(skin + kThrusterEnd, before + kThrusterEnd, kDefinitionSize - kThrusterEnd),
               "the loan keeps the owner field");
    }
    Expect(!std::memcmp(skin, before, sizeof(skin)), "the loan restores the borrowed bytes");
}
}

int main()
{
    CheckPlan();
    CheckStrings();
    CheckDefinitions();
    CheckMarket();
    CheckLoan();
    return failures ? 1 : 0;
}
