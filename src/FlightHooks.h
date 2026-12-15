#pragma once

#include "JC2Traversal.h"

namespace
{

// The first watcher to attach the aim callback owns the shared slots for this process.
// Both ASIs publish the same versioned interface before starting their watchers.
struct FlightHooksV1
{
    using Aim = void (*)(void*, void (*)(void*));
    using Carry = bool (*)(void*, BYTE*, Velocity&);
    using Physics = void (*)(HavokStep, void*, void*, BYTE*, Velocity*, bool, Carry);
    using Glide = void (*)(void*, const void*, void*, bool, bool);

    const void* aimHook;
    Aim wingsuitAim;
    void (*parachuteAim)(void*, bool);
    Physics wingsuitPhysics;
    Carry carry;
    Glide glide;
    bool (*consumeCut)(const BYTE*);
    bool (*suppressReel)(void*);
    bool (*blockReelInput)(const BYTE*);
    bool (*blockReel)(const BYTE*);
};

constexpr auto kParachuteModule = L"JC2ParachuteMomentumFix.asi";
constexpr auto kWingsuitModule = L"JC2Wingsuit.asi";
constexpr auto kFlightHooksExport = "JC2GetFlightHooksV1";

using FlightQuery = const FlightHooksV1* (__cdecl*)();
std::atomic<const FlightHooksV1*> parachuteHooks{};
std::atomic<const FlightHooksV1*> wingsuitHooks{};
std::atomic<PlayerAim> nextAim{};
bool physicsAttached;
bool glideAttached;
bool reelAttached;

const FlightHooksV1* FindFlightHooks(const wchar_t* name)
{
    const auto module = GetModuleHandleW(name);
    const auto query = module ? reinterpret_cast<FlightQuery>(GetProcAddress(module, kFlightHooksExport)) : nullptr;
    return query ? query() : nullptr;
}

bool LegacyFlightLoaded()
{
    const auto module = GetModuleHandleW(kParachuteModule);
    return module && !GetProcAddress(module, kFlightHooksExport);
}

bool SupportedImage()
{
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(image);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < static_cast<LONG>(sizeof(*dos)) ||
        dos->e_lfanew > 0x1000 - static_cast<LONG>(sizeof(IMAGE_NT_HEADERS32)))
        return false;

    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(image + dos->e_lfanew);
    return nt->Signature == IMAGE_NT_SIGNATURE && nt->FileHeader.Machine == IMAGE_FILE_MACHINE_I386 &&
           nt->OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR32_MAGIC &&
           nt->FileHeader.TimeDateStamp == kImageTimestamp && nt->OptionalHeader.SizeOfImage == kImageSize;
}

struct NativeSlot
{
    DWORD slot;
    DWORD native;
    const void* replacement;
};

template <size_t Count>
bool InstallSlots(const NativeSlot (&slots)[Count])
{
    size_t installed = 0;
    for (; installed < Count; ++installed)
    {
        const auto& slot = slots[installed];
        if (!SwapSlot(slot.slot, const_cast<void*>(slot.replacement), image + slot.native))
            break;
    }
    if (installed == Count)
        return true;

    while (installed)
    {
        const auto& slot = slots[--installed];
        SwapSlot(slot.slot, const_cast<BYTE*>(image + slot.native), slot.replacement);
    }
    return false;
}

struct HavokStateCallbacks
{
    DWORD vtable;
    DWORD update;
    DWORD changeState;
};

constexpr HavokStateCallbacks havokCallbacks[]{
    {0xB2667C, 0x5C1F90, 0x5A0D00},
    {0xB26658, 0x5BFDC0, 0x5A0D00},
    {0xB26634, 0x594C40, 0x5B6090},
    {0xB2715C, 0x5970C0, 0x5A0D00},
};

template <size_t State, bool Transition>
void __fastcall DispatchPhysics(void* self, void*, void* context, BYTE* input, Velocity* output)
{
    constexpr auto callbacks = havokCallbacks[State];
    const auto native = reinterpret_cast<HavokStep>(image + (Transition ? callbacks.changeState : callbacks.update));
    if (!context || !input || !output)
    {
        native(self, context, input, output);
        return;
    }

    const auto* parachute = parachuteHooks.load();
    const auto* wingsuit = wingsuitHooks.load();
    const auto carry = !Transition && parachute ? parachute->carry : nullptr;
    if (wingsuit && wingsuit->wingsuitPhysics)
    {
        wingsuit->wingsuitPhysics(native, self, context, input, output, Transition, carry);
        return;
    }

    Velocity requested{};
    const bool restore = carry && carry(context, input, requested);
    native(self, context, input, output);
    if (restore)
        std::memcpy(input + 0x10, &requested, sizeof(requested));
}

template <size_t State, bool Transition>
NativeSlot PhysicsSlot()
{
    constexpr auto callbacks = havokCallbacks[State];
    return {callbacks.vtable + (Transition ? 0x1Cu : 0x18u),
            Transition ? callbacks.changeState : callbacks.update,
            reinterpret_cast<const void*>(&DispatchPhysics<State, Transition>)};
}

void __fastcall DispatchGlide(void* glide, void*, const void* playerRef, void* input)
{
    const auto* wing = wingsuitHooks.load();
    const auto* chute = parachuteHooks.load();
    const auto player = FindLocalPlayer();
    const auto* character = playerRef ? ReadField<const BYTE*>(playerRef, 0) : nullptr;
    const bool local = player.owner && character == player.owner + kCharacterInterfaceOffset;
    const bool cut = local && wing && input && wing->consumeCut(player.owner);
    const bool suppressReel = local && wing && wing->suppressReel(LocalInput(player.owner));
    if (chute && local)
        chute->glide(glide, playerRef, input, cut, suppressReel);
    else
    {
        const OverrideActionPhase command(input, kChuteAction, kPressed, cut);
        const OverrideActionPhase reel(input, kReelInAction, 0, suppressReel);
        reinterpret_cast<CanopyGlide>(image + kCanopyGlideRva)(glide, playerRef, input);
    }
}

bool __fastcall DispatchReel(void* action, void*, const BYTE* character)
{
    const auto* owner = LocalPlayerOwner();
    if (owner && character == owner + kCharacterInterfaceOffset)
    {
        const auto* wing = wingsuitHooks.load();
        const auto* chute = parachuteHooks.load();
        if ((wing && wing->blockReel(owner)) || (chute && chute->blockReel(owner)))
            return false;
    }
    return reinterpret_cast<ReelAvailable>(image + kReelAvailableRva)(action, character);
}

void ContinueAim(void* controller)
{
    const auto* chute = parachuteHooks.load();
    const auto* owner = FindLocalPlayer().owner;
    const bool local = owner && ReadField<const void*>(controller, 0x40) == owner;
    const bool block = local && glideAttached && chute && chute->blockReelInput(owner);
    {
        const OverrideActionPhase reel(block ? LocalInput(owner) : nullptr, kReelInAction, 0, block);
        nextAim.load()(controller);
    }
    if (local && chute)
        chute->parachuteAim(controller, glideAttached && reelAttached);
}

void __fastcall DispatchAim(void* controller)
{
    static std::atomic<DWORD> aimThread{};
    const auto current = GetCurrentThreadId();
    const auto* owner = FindLocalPlayer().owner;
    auto thread = aimThread.load();
    if (!thread && owner && ReadField<const void*>(controller, 0x40) == owner)
    {
        aimThread.compare_exchange_strong(thread, current);
        thread = aimThread.load();
    }
    if (thread != current)
    {
        nextAim.load()(controller);
        return;
    }

    const auto* chute = parachuteHooks.load();
    const auto* wing = wingsuitHooks.load();
    if (!chute)
        chute = FindFlightHooks(kParachuteModule);
    if (!wing)
        wing = FindFlightHooks(kWingsuitModule);
    parachuteHooks.store(chute);
    wingsuitHooks.store(wing);

    static bool commonAttempted;
    if (!commonAttempted && (chute || wing))
    {
        commonAttempted = true;
        const NativeSlot glide[]{{kCanopyGlideSlotRva, kCanopyGlideRva, reinterpret_cast<void*>(&DispatchGlide)}};
        const NativeSlot reel[]{{kReelAvailableSlotRva, kReelAvailableRva, reinterpret_cast<void*>(&DispatchReel)}};
        glideAttached = InstallSlots(glide);
        reelAttached = InstallSlots(reel);
        Log(glideAttached && reelAttached ? "Shared canopy and reel hooks attached.\r\n" :
                                            "Some shared canopy or reel hooks were unavailable.\r\n");
    }

    static bool physicsAttempted;
    if (!physicsAttempted && (wing || (chute && chute->carry)))
    {
        physicsAttempted = true;
        const NativeSlot slots[]{PhysicsSlot<0, false>(), PhysicsSlot<0, true>(),
            PhysicsSlot<1, false>(), PhysicsSlot<1, true>(), PhysicsSlot<2, false>(), PhysicsSlot<2, true>(),
            PhysicsSlot<3, false>(), PhysicsSlot<3, true>()};
        physicsAttached = InstallSlots(slots);
        Log(physicsAttached ? "Character physics attached through the native Havok state callbacks.\r\n" :
                              "Native Havok slots were unavailable. Physics hooks were rolled back.\r\n");
    }

    if (wing && physicsAttached && glideAttached && reelAttached)
        wing->wingsuitAim(controller, &ContinueAim);
    else
        ContinueAim(controller);
}

bool AttachLocalPlayerAim(const void* aim, const FlightHooksV1* chute, const FlightHooksV1* wing)
{
    for (const auto* hooks : {chute, wing})
        if (hooks && aim == hooks->aimHook)
            return true;

    const auto tether = GetModuleHandleW(L"JC2IndependentTether.asi");
    const bool supported = tether ? CallbackFromModule(aim, tether) :
        aim == image + kPlayerAimRva ||
            CallbackFromModule(aim, GetModuleHandleW(L"JC2AdvancedConfiguratorCore.dll"));
    if (!supported)
        return false;

    nextAim.store(reinterpret_cast<PlayerAim>(const_cast<void*>(aim)));
    return SwapSlot(kPlayerAimSlotRva, reinterpret_cast<void*>(&DispatchAim), aim);
}

DWORD WINAPI WaitForLocalPlayer(void*)
{
    wchar_t mutexName[64];
    swprintf_s(mutexName, L"Local\\JC2FlightHooksV1-%lu", GetCurrentProcessId());
    const auto mutex = CreateMutexW(nullptr, FALSE, mutexName);
    if (!mutex)
    {
        Log("Could not create the flight callback installation mutex.\r\n");
        return 0;
    }
    LocalPlayer previous{};
    const void* previousAim = nullptr;
    while (!LegacyFlightLoaded())
    {
        const auto player = FindLocalPlayer();
        const auto* aim = ReadField<const void*>(image, kPlayerAimSlotRva);
        if (player.owner && player.owner == previous.owner && player.device == previous.device && aim == previousAim)
        {
            const auto result = WaitForSingleObject(mutex, 50);
            if (result == WAIT_OBJECT_0 || result == WAIT_ABANDONED)
            {
                const bool attached = AttachLocalPlayerAim(ReadField<const void*>(image, kPlayerAimSlotRva),
                    FindFlightHooks(kParachuteModule), FindFlightHooks(kWingsuitModule));
                ReleaseMutex(mutex);
                if (attached)
                {
                    Log("Shared player callback available.\r\n");
                    break;
                }
            }
        }
        previous = player;
        previousAim = aim;
        Sleep(50);
    }
    CloseHandle(mutex);
    return 0;
}

void WatchForLocalPlayer()
{
    const auto worker = CreateThread(nullptr, 0, &WaitForLocalPlayer, nullptr, 0, nullptr);
    if (!worker)
        Log("Could not start the local player watcher.\r\n");
    else
        CloseHandle(worker);
}
}
