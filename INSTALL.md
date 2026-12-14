# Install

1. Exit Just Cause 2.
2. Extract the Wingsuit preview and the separate Asset Composition preview into the Win32 Steam game folder. Place both ASIs beside `JustCause2.exe`. Keep `wingsuit.jc2mod.json` under `JC2AssetComposition/mods/`. If you have a tuned parachute INI, add the two Wingsuit sections to your existing file.
3. Start the game with a Win32 ASI loader that calls `InitializeASI`. If an ASI already loads in this install, keep the existing loader.
4. For diagnostics, set `Logging=1` under `[Momentum]` before starting the game. Check that `JC2ParachuteMomentumFix.log` reports the mode and that hooks installed. Logging defaults to off.

# Wingsuit Test

For the save-load preview, keep the existing composer and leave the Wingsuit manifest disabled. Load a save and wait for the world to finish loading before pressing E. Use JC2's usual Grapple binding for this test. With `Logging=1`, the plugin records the controller and Havok thread IDs when ready and when the suit first deploys.

1. Open PC Controls, then Wingsuit. Check Deploy Wingsuit, Air Brake, Wingsuit Boost, and Wingsuit Grapple. If an existing profile shows blank new bindings, assign them in Controls or use Restore Defaults to load the composed keyboard map.
2. Jump off a ridge and press E. Dive with W, flare with S, turn with A/D, then use Space to open the chute. Press E again from the chute. Repeat from a fixed grapple.
3. Grapple a fixed point with RMB while flying. Pull up around a lip to check crest release. On a second pass tap or hold Ctrl to detach and brake. Confirm walking and vehicle controls still use their usual bindings.
4. Brush a hillside and then approach a solid wall at moderate speed. Check for a slide or recovery without passing through the surface. Check water entry, death, and entering a vehicle.
5. Set `Enabled=1` under `[WingsuitBooster]` and restart. Hold E from level ground, use Shift until the boost runs out, and release Shift to recharge. Hold Ctrl and Shift together to check the powered climb.
6. If a route fails, include the FPS and `JC2ParachuteMomentumFix.log`. For menu issues, include `JC2AssetComposition.log`.

The preview reuses Rico's stock skydive animations and has no separate suit mesh. Launch and collision feel need in-game testing.

# Modes

Set `Mode` under `[Momentum]` in the INI and restart the game.

- `GlideCarry` preserves forward momentum between physics updates after a mid-reel launch. This is the default.
- `Native` keeps the game's original momentum for comparison.
- `PreRelease` uses the horizontal velocity sampled before grapple release.
- `Threshold` restores horizontal velocity at release and on the first glide update if speed drops below half the saved value.

Set `RopeGrapple=1` under `[Momentum]` to use the rope pull when the canopy is already open. It applies to fixed world anchors. Leave `RopeGrapple=0` for the stock pull. Restart after changing the INI.

With Rope Grapple enabled, `BalancedGlide=1` trades forward speed for lift with the cable detached. A fast launch carries Rico higher than a slow glide. Balanced Glide defaults to on and has no effect when `RopeGrapple=0`. Set `BalancedGlide=0` to use the stock climb with Rope Grapple enabled.

# Test

1. At your usual FPS, grapple across flat ground and open the chute mid-reel. Repeat from the same spot with `/frameratecap=60` in Steam launch options.
2. With `RopeGrapple=1`, grapple an elevated lip with the canopy open. Pull back on one pass and hold forward on another. Check that pulling back releases near the crest and holding forward keeps reeling toward the anchor. Press your Reel In binding during a longer pull and check that the chute closes and the stock reel takes over.
3. With Independent Tether enabled, leave a completed tether attached and repeat the lip test. Check that the completed tether stays attached and can still be released with its own controls. Cut the chute and try a fresh grapple in freefall and again after landing.
4. With both options enabled, pull up in free glide after a fast launch and after opening the chute at low speed. Check that the fast launch climbs farther and that both climbs taper off.
5. To report an issue, retry with `Logging=1` and save `JC2ParachuteMomentumFix.log` before restarting. Include the FPS, the action and any other grapple or parachute mods in use. For a missed shot, note roughly how far away the target was and whether the crosshair indicated a valid target.

To disable wingsuit flight, set `[Wingsuit] Enabled=0`. Remove `JC2AssetComposition/mods/wingsuit.jc2mod.json` to remove the Controls page. To uninstall the full parachute mod, remove its ASI and INI. Other mods may still use Asset Composition.
