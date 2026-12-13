# JC2 Parachute Momentum Fix

Preview for the 32-bit Steam executable 1.0.0.2. The plugin only checks momentum during mid-reel parachute deployment and the first glide update.

The game samples velocity after releasing the grapple, then uses that velocity to calculate the launch. The plugin takes a sample before release and restores the horizontal component if the new sample falls below half the saved speed. It makes the same check when the gliding controller first reads back the submitted launch, within 100 ms. Both checks require at least 2 m/s of saved horizontal speed. The game still computes launch lift, glide and drag.

The patch point and call signatures were verified against the Steam executable. The cause of the high-FPS stall still needs in-game confirmation. The log records the original samples and any corrections.

See [installation and test steps](INSTALL.md).

## Build

```powershell
cmake -S . -B build -A Win32
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
cmake --install build --config Release --prefix releases/0.1.0-preview
```
