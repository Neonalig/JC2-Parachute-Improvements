# JC2 Parachute Momentum Fix

Preserves forward momentum when Rico opens the parachute mid-grapple. Supports the Win32 Steam executable 1.0.0.2.

JC2 can consume a glide command before the controller submits another. On those physics steps, the fix uses Rico's current forward velocity. The correction starts at a mid-reel launch and ends when the canopy closes or the character leaves Havok's Flying state. The game still controls fresh glide commands, lateral steering and vertical movement.

The fix works per physics step and requires no FPS cap. Set `Logging=1` in the INI to record the launch and the first 1.5 seconds of glide.

See [installation and test steps](INSTALL.md).

## Build

```powershell
cmake -S . -B build -A Win32
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
cmake --install build --config Release --prefix releases/1.0.0
```
