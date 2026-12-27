# Parachute Improvements

![Parachute Improvements](artwork/cover.png)

Keep forward speed when opening the parachute mid-grapple. Glide Carry, stock grapple pull and stock Reel In are the defaults. Rico releases a fixed anchor within 5 m. Moving targets retain the stock pull.

- Enable Rope Grapple to swing around a fixed anchor. Balanced Glide trades speed for lift after a swing.
- Turn on Parachute Fine Aim for aiming and scope zoom under the canopy.
- Thrusters With Skins keeps the DLC thrusters on every parachute skin.

[Wingsuit](https://github.com/Neonalig/JC2-Wingsuit) and [Independent Tether](https://github.com/Neonalig/JC2-Independent-Tether) are optional. Originally released as JC2 Parachute Momentum Fix.

The release distance uses `ParachuteSettings/AirControl/SlingshotBreakDistance` in JC3's `rico_custom_movement.cmtunec`, as applied by the native slingshot update. JC4's embedded `CharacterAirMovementSettings` schema also defaults to 5 m.

Requires Steam Just Cause 2 (Win32 1.0.0.2), a Win32 ASI loader and [Asset Composition](https://github.com/Neonalig/JC2-Asset-Composition). See [installation and settings](INSTALL.md).

## Build

Check out Asset Composition and [Vortex Extension](https://github.com/Neonalig/JC2-Vortex-Extension) beside Parachute Improvements. Run from the workspace root in PowerShell 7.4 or later.

```powershell
& './Vortex Extension/build-fomods.ps1' -Project 'Parachute Improvements'
```

[Nexus Mods](https://www.nexusmods.com/games/justcause2/mods) | [Download Vortex](https://www.nexusmods.com/site/mods/1) | [MIT license](LICENSE)

Just Cause 2 © 2010 Square Enix Ltd. Developed by Avalanche Studios. All game assets, trademarks and other third-party materials belong to their respective owners. This unofficial project is not affiliated with or endorsed by Square Enix or Avalanche Studios.
