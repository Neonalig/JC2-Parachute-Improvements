#include "FlightHooks.h"

namespace
{
bool CheckOwnership(void** slot, const FlightHooksV1* parachute, const FlightHooksV1* wingsuit)
{
    const auto* native = image + kPlayerAimRva;
    nextAim.store(nullptr);
    *slot = const_cast<BYTE*>(native);
    if (!AttachLocalPlayerAim(*slot, parachute, wingsuit) ||
        *slot != reinterpret_cast<const void*>(&DispatchAim) ||
        nextAim.load() != reinterpret_cast<PlayerAim>(const_cast<BYTE*>(native)))
        return false;

    FlightHooksV1 host{};
    host.aimHook = *slot;
    // The second watcher sees the first one's dispatcher and leaves the native chain intact.
    return AttachLocalPlayerAim(*slot, parachute ? &host : nullptr, wingsuit ? &host : nullptr) &&
        *slot == host.aimHook && nextAim.load() == reinterpret_cast<PlayerAim>(const_cast<BYTE*>(native));
}

bool CheckPeer(void** slot, bool parachuteFirst)
{
    FlightHooksV1 peer{};
    void* previous = slot + 1;
    peer.aimHook = previous;
    *slot = previous;
    nextAim.store(nullptr);
    return AttachLocalPlayerAim(*slot, parachuteFirst ? &peer : nullptr, parachuteFirst ? nullptr : &peer) &&
        *slot == previous && !nextAim.load();
}

// A slot another mod hooked first, such as a Hoverboard physics hook, is chained rather than refused.
bool CheckChain(BYTE* fixture)
{
    auto** first = reinterpret_cast<void**>(fixture + 0x100);
    auto** second = reinterpret_cast<void**>(fixture + 0x104);
    *first = fixture + 0x400;
    *second = fixture + 0x800;
    std::atomic<const void*> nextFirst{};
    std::atomic<const void*> nextSecond{};
    const NativeSlot slots[]{{0x100, fixture + 0x500, &nextFirst}, {0x104, fixture + 0x504, &nextSecond}};
    return InstallSlots(slots) && *first == fixture + 0x500 && *second == fixture + 0x504 &&
        nextFirst.load() == fixture + 0x400 && nextSecond.load() == fixture + 0x800;
}

bool CheckRollback(BYTE* fixture)
{
    auto** first = reinterpret_cast<void**>(fixture + 0x100);
    auto** second = reinterpret_cast<void**>(fixture + 0x104);
    *first = fixture + 0x400;
    *second = nullptr;
    std::atomic<const void*> nextFirst{};
    std::atomic<const void*> nextSecond{};
    const NativeSlot slots[]{{0x100, fixture + 0x500, &nextFirst}, {0x104, fixture + 0x504, &nextSecond}};
    return !InstallSlots(slots) && *first == fixture + 0x400 && !*second;
}

// A slot that already holds the dispatcher is never chained to itself.
bool CheckSelf(BYTE* fixture)
{
    auto** first = reinterpret_cast<void**>(fixture + 0x100);
    *first = fixture + 0x500;
    std::atomic<const void*> nextFirst{fixture + 0x400};
    const NativeSlot slots[]{{0x100, fixture + 0x500, &nextFirst}};
    return !InstallSlots(slots) && *first == fixture + 0x500 && nextFirst.load() == fixture + 0x400;
}

bool CheckExports(int count, wchar_t** paths)
{
    for (int i = 0; i < count; ++i)
    {
        const auto module = LoadLibraryExW(paths[i], nullptr,
            LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!module || !GetProcAddress(module, "InitializeASI"))
            return false;
        const auto* name = std::wcsrchr(paths[i], L'\\') + 1;
        const bool parachute = _wcsicmp(name, kParachuteModule) == 0;
        const bool wingsuit = _wcsicmp(name, kWingsuitModule) == 0;
        const bool tether = _wcsicmp(name, L"JC2IndependentTether.asi") == 0;
        if (!(parachute || wingsuit || tether) ||
            !!GetProcAddress(module, kFlightHooksExport) != (parachute || wingsuit) ||
            !!GetProcAddress(module, "JC2ParachuteKeepsGrapplePivot") != parachute ||
            !!GetProcAddress(module, "JC2WingsuitKeepsGrapplePivot") != wingsuit ||
            !!GetProcAddress(module, "JC2ReleasePivotKeepingPose") != tether)
            return false;
    }
    return true;
}
}

int wmain(int argc, wchar_t** argv)
{
    if (argc > 1)
        return CheckExports(argc - 1, argv + 1) ? 0 : 1;

    const auto fixture = static_cast<BYTE*>(VirtualAlloc(nullptr, kPlayerAimSlotRva + sizeof(void*),
        MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    if (!fixture || GetModuleHandleW(L"JC2IndependentTether.asi"))
        return 1;
    image = fixture;
    auto** slot = reinterpret_cast<void**>(fixture + kPlayerAimSlotRva);
    FlightHooksV1 parachute{};
    FlightHooksV1 wingsuit{};
    const bool ok = CheckOwnership(slot, &parachute, nullptr) && CheckOwnership(slot, nullptr, &wingsuit) &&
        CheckPeer(slot, true) && CheckPeer(slot, false) && CheckChain(fixture) && CheckRollback(fixture) &&
        CheckSelf(fixture);
    VirtualFree(fixture, 0, MEM_RELEASE);
    if (!ok)
        std::fputs("Shared flight callback ownership, chaining or rollback failed.\n", stderr);
    return ok ? 0 : 1;
}
