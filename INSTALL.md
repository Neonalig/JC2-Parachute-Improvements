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

# Test

1. At your usual FPS, grapple across flat ground and open the chute mid-reel. Repeat from the same spot with `/frameratecap=60` in Steam launch options.
2. Check that steering, closing the chute and opening it again in freefall still feel normal. Try grappling with the chute already open and landing after a glide.
3. To report an issue, retry with `Logging=1` and save `JC2ParachuteMomentumFix.log` before restarting. Include the FPS, the action and any other grapple or parachute mods in use.

To uninstall, exit the game and remove `JC2ParachuteMomentumFix.asi` and `JC2ParachuteMomentumFix.ini`.
