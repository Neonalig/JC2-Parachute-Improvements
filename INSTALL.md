# Parachute Improvements

Install [Asset Composition](https://github.com/Neonalig/JC2-Asset-Composition). Open **Mods** in the main or pause menu, choose this mod and accept changes. Settings apply on resume, without a restart. For manual installation, extract the game files beside JustCause2.exe, skipping the fomod folder. Settings are saved per profile.

Requires Just Cause 2 on Steam (Win32 1.0.0.2) and a Win32 ASI loader that calls `InitializeASI`.

## Install

1. Exit JC2. In Vortex, install the ZIP from Mods, select options and deploy. For a manual install, extract the files beside `JustCause2.exe`. You can skip the `fomod` folder.
2. Keep the ASI and its settings descriptor together in the same installation.
3. Saved changes apply on resume. `AirBrakeCutSpeed` and `Logging` apply at once; the rest wait until Rico is out of the chute with no grapple attached. Set `Logging=1` under `[Momentum]` to create `ParachuteImprovements.log`. Edits made to the INI outside the Mods menu still need a restart.

## Upgrade From the Combined Plugin

1. Back up `JC2ParachuteMomentumFix.ini` outside the game folder. Disable or uninstall the old combined package in Vortex and purge its files. For a manual install, remove the old ASI and INI, including any ASI copy in `scripts` or `plugins`. Remove the old `AssetComposition/mods/wingsuit.jc2mod.json` contribution.
2. Install Parachute Improvements. Its canopy ASI and INI retain the original names. Copy tuned values from the old `[Momentum]` section into the installed INI.
3. To keep Wingsuit, install its separate package. Copy `[Wingsuit]` and `[WingsuitBooster]` into `JC2Wingsuit.ini`, or merge their values with the new file. Set each mod's logging separately. Asset Composition retains your bindings. Asset Composition owns `compose.enabled`.

Use either the legacy combined package or the split packages. For the stock pull and stock Reel In after an upgrade, set `RopeGrapple=0` and `NativeReelIn=1`. Keep your old values to preserve the old behavior.

## Settings

| Setting | Default | Effect |
| --- | --- | --- |
| `Mode` | `GlideCarry` | Keeps forward speed between physics steps after a mid-reel launch. `Native` uses stock momentum. `PreRelease` carries the speed sampled before release. `Threshold` restores saved speed when it drops below half. |
| `RopeGrapple` | `0` | Set to `1` to swing from fixed anchors. Pull back to release near the crest or hold forward to reel. Moving targets use the stock pull. |
| `NativeReelIn` | `1` | Keeps Reel In and resumes a fixed grapple after a manual cut. Set to `0` to disable both. |
| `AirBrake` | `1` | Hold Crouch (Left Ctrl by default) to slow horizontal travel and cut the chute in free glide. |
| `AirBrakeCutSpeed` | `8` | Cut the chute at this horizontal speed in m/s while braking. Range 3 to 20. |
| `ReleaseCloseGrapple` | `1` | Releases the parachute grapple less than 5 m from a fixed anchor. Applies to stock pull and Rope Grapple. |
| `BalancedGlide` | `1` | Trades speed for lift with the rope detached. Applies when `RopeGrapple=1`. |
| `ParachuteFineAim` | `1` | Use Fine Aim and scope zoom under the open parachute. A grapple still cancels Fine Aim. Set to `0` for stock behaviour. |
| `SkinThrusters` | `1` | Adds the DLC thrusters to every parachute skin once the Thrusters item is unlocked. Set to `0` for the stock one-or-the-other rule. |

Use [Independent Tether](https://github.com/Neonalig/JC2-Independent-Tether) for canopy rope support.

## Gameplay Checks

Hold Crouch in free glide and release early. Check that the chute stays open. Hold Crouch until the chute cuts at low speed. Repeat with Air Brake disabled. Grapple a distant fixed point in [Wingsuit](https://github.com/Neonalig/JC2-Wingsuit), open the chute and cut while the line is taut. Check that the reel resumes with both Stock Pull and Rope Swing. Repeat with a moving vehicle to check stock behavior.

1. With the defaults, grapple across flat ground and open the chute mid-reel. Repeat from the same spot uncapped and with `/frameratecap=60`. Check forward speed, the stock pull and Reel In.
2. Set `RopeGrapple=1`. Swing from a fixed lip. Pull back to release, hold forward to reel, and press Reel In on a separate pass. Grapple a moving target to check the stock pull.
3. Pull up in free glide after a fast launch and a slow launch. With Balanced Glide, the fast launch should climb farther. Repeat with `BalancedGlide=0`.
4. With Independent Tether installed, repeat the lip test while a completed tether is active. Check that Release Tether still works. With Wingsuit installed, deploy from the chute and open the chute again in flight.
5. Grapple a fixed lip under the chute. Release the button and check that the wire detaches less than 5 m from the anchor. Repeat with steering held and at different approach speeds. Repeat with Rope Grapple on, then with `ReleaseCloseGrapple=0`. Press Reel In before the release to check the native reel transition.
6. Live settings: open the chute, pause and change Launch Momentum, Rope Grapple, Air Brake and Balanced Glide in Mods. Resume and check the current glide keeps the old behaviour, then land and redeploy to check the new behaviour. With `Logging=1`, check one `Applied saved settings` line per save. Toggle Diagnostic Logging mid-session and check the log appends rather than restarts.
7. Upgrade a tuned combined install. Check the two independent INIs, old ASI removal and saved controls. Include the FPS and mod logs when reporting a failure.
8. To compare DLC thruster speed, use `Mode=Native`, `RopeGrapple=0` and `Logging=1`. From the same open-glide heading and starting speed, hold the thrusters for two seconds with neutral steering and no grapple. Run once at 60 FPS and once above 60 FPS. Compare the `DLC thrusters` log lines for horizontal speed, timestep and force.
9. Parachute Fine Aim: set `ParachuteFineAim=1` and `Logging=1`. Open the chute with a pistol, an assault rifle and a sniper rifle in turn. Hold Fine Aim and check the camera, crosshair and FOV. With the sniper, step through both scope stages, fire, and unzoom. Fire the grapple while aiming and check Fine Aim ends. Land and close the chute while scoped and check the camera returns to normal with no stuck zoom. Repeat with Quick Aim from [UI Tweaks](https://github.com/Neonalig/JC2-UI-Tweaks), and with Wingsuit to check it is unchanged. Include the `Allowed fine aim under the parachute` and `Parachute fine aim mode changed` log lines when reporting a camera or FOV problem. The log shows "Parachute Fine Aim attached to the native fine aim update." and, if another mod hooked a fine aim call first, "Fine aim call 0x... already calls ... Chained to it."
10. Thrusters With Skins: needs the Parachute Thrusters DLC and at least one skin DLC. Set `Logging=1`. The log shows `Thrusters With Skins attached to the canopy definition lookups` on load. Equip the Chaos, Scorpion or Firestorm parachute from the Black Market. The log shows `Added thrusters to the parachute the game is applying` with a new parachute id. Land, open the chute and check the canopy shows the chosen skin's texture with both jets, then hold the thruster key and check the thrust meter and speed. Wait a few seconds on foot and check no `Added thrusters to the shown parachute` line follows with the old id. Equip a second skin and repeat. Save, reload and check the thrusters come back on the skin. Equip the Default Parachute and repeat. Equip the thruster parachute and check nothing is added. Set Thrusters With Skins to Disabled on foot, resume and check the log shows `Removed borrowed thrusters` and the skin keeps its texture with no jets. Include the `Thrusters With Skins` and `parachute` log lines when reporting a problem.
11. Momentum with [Hoverboard](https://github.com/Neonalig/JC2-Hoverboard): install Hoverboard and Parachute Improvements together with `Logging=1`. The parachute log should show `Canopy carry registered on the four Havok Update sites.` and `Character physics run through the Asset Composition hook manager.`. The Asset Composition log lists the `Hook order on Havok.` lines, with `jc2.hoverboard` before `jc2.wingsuit` before `jc2.parachute-improvements`. Grapple across flat ground and open the chute mid-reel: the first `Glide` line should show a nonzero `after force integration` value and Rico should keep his forward speed. Ride the hoverboard afterwards to check it still works.
12. Skin after death: with Thrusters With Skins on, equip a skin from the Black Market, then die in free roam without saving. After respawn open the chute and check the skin and its jets are back. The log shows `Stored parachute ... as the active parachute` when the skin is equipped and `Added thrusters to the parachute the game is applying` with the skin id after the reload.
