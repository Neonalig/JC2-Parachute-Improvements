# JC2 Parachute Momentum Fix

Preserves forward momentum when Rico opens the parachute mid-grapple. Supports the Win32 Steam executable 1.0.0.2.

`RopeGrapple=1` adds a reeling rope that pulls Rico toward fixed world anchors while preserving sideways swing speed. Pull back to release near the crest or hold forward to reel toward the anchor. Use Reel In to cut the chute and take over with the stock reel. Rope Grapple defaults to off.

`BalancedGlide=1` trades forward speed for lift after a pull. It defaults to on and only takes effect with Rope Grapple enabled.

JC2 can consume a glide command before the controller submits another. On those physics steps, the fix uses Rico's current forward velocity. The correction starts at a mid-reel launch and ends when the canopy closes or the character leaves Havok's Flying state. The game still controls fresh glide commands, lateral steering and vertical movement.

The fix works per physics step and requires no FPS cap. Set `Logging=1` in the INI to record the launch and the first 1.5 seconds of glide.

## Wingsuit

Press E in the air to deploy. W dives, S flares, and A/D turn. Ctrl brakes and releases a live grapple, Shift boosts when enabled, RMB grapples in the wingsuit, and Space opens the parachute. Asset Composition 0.3.0 adds the Wingsuit page under PC Controls, reads saved bindings and displays the deploy prompt.

The suit carries launch speed into flight and applies lift, drag, and rope tension on Havok steps. A dive builds speed, a flare trades speed for height, and a fixed grapple pulls Rico toward the anchor and releases on the pass or at the end of the reel. Shallow hits lose inward velocity. A hard hit folds the suit and gives control back to JC2 at reduced speed.

The suit uses JC2's skydive pose, pitch and turn blends, and landing animations. The booster adds hold-E takeoff, limited thrust, recharge, and a climb when brake and boost are held together. Set `[WingsuitBooster] Enabled=1` to opt in. Both forms have tuning settings in `JC2ParachuteMomentumFix.ini`.

## Flight references

- JC3 uses distinct deploy, steer, brake, grapple and boost controls. Its Bavarium suit adds a held deploy launch, sustained thrust and tighter braking turns. The installed character data also defines separate standard and powered wingsuit camera references. [JC3 Controls](https://www.shortcutposters.com/games/just-cause-3/), [Sky Fortress FAQ](https://steamcommunity.com/app/225540/discussions/0/405693392930748967/)
- JC4 emphasizes grapple launches, dives to regain speed, and quick parachute transitions. The Skystriker adds limited, rechargeable thrust. The mod approximates these behaviors with tunable JC2 flight forces. [Square Enix wingsuit guide](https://www.square-enix-games.com/en_GB/news/just-cause-4-wingsuit-tips), [Skystriker reference](https://justcause.fandom.com/wiki/Wingsuit)

See [installation and test steps](INSTALL.md).

## Build

Keep the Asset Composition repository beside this project or set `JC2_CONTROLS_SDK` in CMake to the folder containing `JC2Controls.h`.

```powershell
cmake -S . -B build -A Win32
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
cmake --install build --config Release --prefix releases/2.1.0
```
