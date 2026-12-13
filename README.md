# JC2 Parachute Momentum Fix

Preview for the 32-bit Steam executable 1.0.0.2. The plugin only checks momentum during mid-reel parachute deployment and the first glide update.

The game computes the launch from a velocity sample taken after releasing the grapple. That calculation has no timestep input. The glide controller reads a timestep when it takes over. With `Logging=1`, the log records horizontal speed before and after release, the submitted launch, and the first 1.5 seconds of glide updates. The trace separates physics feedback, force integration, and the controller's final velocity constraints. Havok samples include the movement state (2 is In Air, 4 is Flying), the requested flight flag, the age of the last glide command, and the speeds requested, read and written by the physics step.

The default mode feeds the launch calculation the horizontal velocity sampled before release. The native launch formula still computes the actual launch, including lift and speed limits. The high-FPS cause still needs in-game confirmation.

The Havok Flying state returns the requested velocity. JC2 consumes and clears each glide contribution before the next physics step. After a mid-reel launch, `GlideCarry` preserves existing forward motion on steps without a fresh glide command while the character is using the animated parachute's native open or opening state. It uses current physics velocity so an impact cannot restore an earlier speed. Fresh glide commands, lateral steering, vertical movement and stronger or opposing requests follow the native path.

See [installation and test steps](INSTALL.md).

## Build

```powershell
cmake -S . -B build -A Win32
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
cmake --install build --config Release --prefix releases/0.2.7-preview
```
