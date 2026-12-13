# Install

1. Exit Just Cause 2.
2. Copy `JC2ParachuteMomentumFix.asi` and `JC2ParachuteMomentumFix.ini` next to `JustCause2.exe`.
3. Start the game with a Win32 ASI loader that calls `InitializeASI`. If an ASI already loads in this install, keep the existing loader.
4. For diagnostics, set `Logging=1` under `[Momentum]` before starting the game. Check that `JC2ParachuteMomentumFix.log` reports the mode and that hooks installed. Logging defaults to off.

# Modes

Set `Mode` under `[Momentum]` in the INI and restart the game.

- `GlideCarry` preserves forward momentum between physics updates after a mid-reel launch. This is the default.
- `Native` keeps the game's original momentum for comparison.
- `PreRelease` uses the horizontal velocity sampled before grapple release.
- `Threshold` uses the earlier preview's 50% recovery check at release and on the first glide update.

Set `RopeGrapple=1` under `[Momentum]` to use the rope pull when the canopy is already open. It applies to fixed world anchors. Leave `RopeGrapple=0` for the stock pull. Restart after changing the INI.

Set `BalancedGlide=1` to trade forward speed for lift with the cable detached. A fast launch carries Rico higher than a slow glide. `BalancedGlide=0` uses the stock climb.

# Test

1. At your usual FPS, grapple across flat ground and open the chute mid-reel. Repeat from the same spot with `/frameratecap=60` in Steam launch options.
2. With `RopeGrapple=1`, open the chute before grappling. Try an elevated lip from straight on and from the side. Check that Rico pulls upward and carries speed past the lip. Try releasing manually and landing. Close the chute while a distant fixed anchor is still pulling. Check that the stock reel takes over and keeps pulling until Rico reaches the anchor.
3. With Independent Tether enabled, leave a completed tether attached and repeat the lip test. Check that the completed tether stays attached and can still be released with its own controls. Cut the chute and try a fresh grapple in freefall and again after landing.
4. With `BalancedGlide=1`, pull up in free glide after a fast launch and after opening the chute at low speed. Check that the fast launch climbs farther and that both climbs taper off.
5. To report an issue, retry with `Logging=1` and save `JC2ParachuteMomentumFix.log` before restarting. Include the FPS, the action and any other grapple or parachute mods in use. For a missed shot, note roughly how far away the target was and whether the crosshair indicated a valid target.

To uninstall, exit the game and remove `JC2ParachuteMomentumFix.asi` and `JC2ParachuteMomentumFix.ini`.
