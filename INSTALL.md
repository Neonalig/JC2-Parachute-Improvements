# Install

1. Exit Just Cause 2.
2. Extract Wingsuit 2.1.0 beside `JustCause2.exe` in the Win32 Steam game folder. Install Asset Composition 0.3.0 or newer from its separate ZIP for the Controls page, saved bindings and HUD prompts. If you have a tuned parachute INI, add the two Wingsuit sections to your existing file.
3. Start the game with a Win32 ASI loader that calls `InitializeASI`. If an ASI already loads in this install, keep the existing loader.
4. For diagnostics, set `Logging=1` under `[Momentum]` before starting the game. Check that `JC2ParachuteMomentumFix.log` reports the mode and that the native controller is ready. Logging defaults to off.

# Wingsuit Test

With `Logging=1`, the plugin records the native controller callback and the controller and Havok thread IDs.

1. Check **PC Controls > Wingsuit** for the default bindings, **Accept Changes**, and the close button. Load a save and confirm Rico can move. With logging enabled, look for `Character physics attached through the native Havok state callbacks.`
2. Jump off a ridge. Check that **Deploy Wingsuit** shows your binding in the HUD, then tap it. Dive with W, flare with S, and bank with A/D. Orbit with the mouse and check that the flight direction stays steady. Check that a low-speed flare cannot climb. Press Space to open the chute, then tap **Deploy Wingsuit** once to cut the chute and glide. Repeat while reeling toward a fixed point. Check that forward speed carries through the chute cut. The prompt should disappear in wingsuit flight, on landing, and during ragdoll.
3. Tap Deploy Wingsuit during flight and check the suit stays open and the deploy prompt stays hidden. Install Independent Tether 2.0.11 preview or newer separately for pose-preserving grapple release. Grapple a fixed point to the side and bank toward the corner. Hold S and grapple the ground ahead and off to one side. Turn the camera left through a full circle as the hook pulls. Check that Rico stays in the flight pose through release and can fire another grapple.
4. Hold Ctrl while flying low over level ground. Check that Rico slows and returns to walking on contact. In open air, check that a brief tap slows the glide and a full brake folds the suit only once speed is low. Confirm walking and vehicle controls still use their usual bindings.
5. Brush a hillside and then approach a solid wall at moderate speed. Check for a slide or recovery without passing through the surface. Check water entry, death, and entering a vehicle.
6. Set `Enabled=1` under `[WingsuitBooster]` and restart. Hold E from level ground, use Shift until the boost runs out, and release Shift to recharge. Hold Ctrl and Shift together to check the powered climb.
7. If a route fails, include the FPS and `JC2ParachuteMomentumFix.log`. For menu issues, include `JC2AssetComposition.log`.

The suit banks Rico's stock skydive pose with the flight direction. Set `CameraDistanceScale` under `[Wingsuit]` to adjust the orbit distance.

# Modes

Set `Mode` under `[Momentum]` in the INI and restart the game.

- `GlideCarry` preserves forward momentum between physics updates after a mid-reel launch. This is the default.
- `Native` keeps the game's original momentum for comparison.
- `PreRelease` uses the horizontal velocity sampled before grapple release.
- `Threshold` restores horizontal velocity at release and on the first glide update if speed drops below half the saved value.

Set `RopeGrapple=1` under `[Momentum]` to use the rope pull when the canopy is already open. It applies to fixed world anchors. Leave `RopeGrapple=0` for the stock pull. Restart after changing the INI.

Set `NativeReelIn=1` under `[Momentum]` to restore the stock Reel In prompt and command while parachuting. If the Reel In and Deploy Wingsuit bindings match, Deploy Wingsuit takes priority in the air. Use a separate Reel In binding to manually reel in while airborne.

With Rope Grapple enabled, `BalancedGlide=1` trades forward speed for lift with the cable detached. A fast launch carries Rico higher than a slow glide. Balanced Glide defaults to on and has no effect when `RopeGrapple=0`. Set `BalancedGlide=0` to use the stock climb with Rope Grapple enabled.

Set `ImpactDamage` under `[Wingsuit]` from 0 to 3. At 1, each m/s into a surface above 4 costs 2.5% of maximum health. Native damage counts toward the total. Extra damage leaves at least 1% health. Set 0 for native damage only.

# Test

Compare a fast dive into the ground with a head-on wall hit. Skim a wall at a shallow angle and check that flight continues. Brush foliage and listen for a rustle. With logging enabled, check the impact speed and health in the log.

1. At your usual FPS, grapple across flat ground and open the chute mid-reel. Repeat from the same spot with `/frameratecap=60` in Steam launch options.
2. With `RopeGrapple=1`, grapple an elevated lip with the canopy open. Pull back on one pass and hold forward on another. Check that pulling back releases near the crest and holding forward keeps reeling toward the anchor. With `NativeReelIn=1`, press a separate Reel In binding during a longer pull and check that the chute closes and the stock reel takes over.
3. With Independent Tether enabled, leave a completed tether attached and repeat the lip test. Check that the completed tether stays attached and can still be released with its own controls. Cut the chute and try a fresh grapple in freefall and again after landing.
4. With both options enabled, pull up in free glide after a fast launch and after opening the chute at low speed. Check that the fast launch climbs farther and that both climbs taper off.
5. To report an issue, retry with `Logging=1` and save `JC2ParachuteMomentumFix.log` before restarting. Include the FPS, the action and any other grapple or parachute mods in use. For a missed shot, note roughly how far away the target was and whether the crosshair indicated a valid target.

To disable wingsuit flight, set `[Wingsuit] Enabled=0`. Remove `JC2AssetComposition/mods/wingsuit.jc2mod.json` to remove the Controls page. To uninstall the full parachute mod, remove its ASI and INI. Other mods may still use Asset Composition.
