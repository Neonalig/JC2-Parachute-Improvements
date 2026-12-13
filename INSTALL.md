# Install

1. Exit Just Cause 2.
2. Copy `JC2ParachuteMomentumFix.asi` and `JC2ParachuteMomentumFix.ini` next to `JustCause2.exe`.
3. Start the game with a Win32 ASI loader that calls `InitializeASI`. If an ASI already loads in this install, keep the existing loader.
4. For diagnostics, set `Logging=1` under `[Momentum]` before starting the game. Check that `JC2ParachuteMomentumFix.log` reports the mode and that hooks installed. Logging defaults to off.

# Modes

Set `Mode` under `[Momentum]` in the INI and restart the game.

- `PreRelease` feeds the game's launch calculation the horizontal sample taken before release, with no cutoff. This is the default.
- `Native` keeps the game's original momentum.
- `GlideCarry` preserves live forward momentum between updates while the parachute is active after a mid-reel launch. This fix is a preview.
- `Threshold` uses the previous preview's 50% recovery check at release and on the first glide update.

# Test

1. Set `Logging=1` and start the game. At 120 FPS or higher, grapple across flat ground and open the chute mid-reel. Repeat several times using the same anchor and release point.
2. Compare `Native` and `GlideCarry` at the same FPS. Run `Native` again with `/frameratecap=60` and, if needed, `/frameratecap=30` in Steam launch options.
3. Also try opening the chute in freefall and grappling with the chute already open.
4. Save the log from each run before restarting. Include the observed FPS and whether Rico carried forward or stalled.

To uninstall, exit the game and remove `JC2ParachuteMomentumFix.asi` and `JC2ParachuteMomentumFix.ini`.
