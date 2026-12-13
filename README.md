# JC2 Parachute Momentum Fix

Preserves forward momentum when Rico opens the parachute mid-grapple. Supports the Win32 Steam executable 1.0.0.2.

The 2.0 preview adds `RopeGrapple=1` for grappling with the canopy already open. A reeling rope pulls Rico toward a fixed world anchor while preserving the swing around it. The rope uses the game's simulation timestep. Pull back to release near the crest, or hold forward to keep reeling toward the anchor. Use Reel In to cut the chute and switch to the normal reel. The option defaults to off. `BalancedGlide=1` makes cable-free climbing spend forward speed. It also defaults to off.

JC2 can consume a glide command before the controller submits another. On those physics steps, the fix uses Rico's current forward velocity. The correction starts at a mid-reel launch and ends when the canopy closes or the character leaves Havok's Flying state. The game still controls fresh glide commands, lateral steering and vertical movement.

The fix works per physics step and requires no FPS cap. Set `Logging=1` in the INI to record the launch and the first 1.5 seconds of glide.

See [installation and test steps](INSTALL.md).

## Build

```powershell
cmake -S . -B build -A Win32
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
cmake --install build --config Release --prefix releases/2.0.0-preview.8
```
