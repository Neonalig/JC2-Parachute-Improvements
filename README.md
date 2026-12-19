# Parachute Improvements

![Parachute Improvements](artwork/cover.png)

Requires Asset Composition 0.11.0 or later.

Keep forward speed when Rico opens the parachute mid-grapple. Glide Carry, stock grapple pull and stock Reel In are the defaults. Parachute grapples release less than 5 m from a fixed anchor. Enable Rope Grapple to swing around fixed anchors. Balanced Glide trades speed for lift after a swing. Moving targets keep the stock pull. Parachute Fine Aim allows Fine Aim and scope zoom under the open chute. Thrusters With Skins keeps the DLC thrusters on every parachute skin.

The release distance uses `ParachuteSettings/AirControl/SlingshotBreakDistance` in JC3's `rico_custom_movement.cmtunec`, as applied by the native slingshot update. JC4's embedded `CharacterAirMovementSettings` schema also defaults to 5 m.

Requires Just Cause 2 on Steam (Win32 1.0.0.2) and an ASI loader that calls `InitializeASI`. Wingsuit and Independent Tether are optional.

- [Install, upgrade and test](INSTALL.md)
- [Find Just Cause 2 mods on Nexus Mods](https://www.nexusmods.com/games/justcause2/mods)
- [Download Vortex](https://www.nexusmods.com/site/mods/1)

## Build

```powershell
cmake -S . -B build -A Win32
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
cmake --install build --config Release --prefix build/stage
```

Originally released as JC2 Parachute Momentum Fix. [MIT license](LICENSE).

Just Cause 2 © 2010 Square Enix Ltd. Developed by Avalanche Studios. All game assets, trademarks and other third-party materials belong to their respective owners. This unofficial project is not affiliated with or endorsed by Square Enix or Avalanche Studios.
