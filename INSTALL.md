# Install

1. Exit Just Cause 2.
2. Copy `JC2ParachuteMomentumFix.asi` next to `JustCause2.exe`.
3. Start the game with a Win32 ASI loader that calls `InitializeASI`. If an ASI already loads in this install, keep the existing loader.
4. Check that `JC2ParachuteMomentumFix.log` appears and reports that hooks installed.

# Test

1. At 120 FPS or higher, grapple across flat ground and open the chute mid-reel. Repeat several times using the same anchor and release point.
2. Repeat with the ASI removed at the same FPS. Then compare with `/frameratecap=60` and, if needed, `/frameratecap=30` in Steam launch options.
3. With the ASI installed, also try opening the chute in freefall and grappling with the chute already open.
4. Save the log from each patched run before restarting. Include the observed FPS and whether Rico carried forward or stalled.

To uninstall, exit the game and remove `JC2ParachuteMomentumFix.asi`.
