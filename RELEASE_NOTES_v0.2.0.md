# NACHTKERN Engine v0.2.0 — Physics & Interaction

**Early Development / Pre-Alpha**

NACHTKERN 0.2.0 extends the Linux-first C++23 engine with Jolt-based physics, an optional physics-driven first-person controller, and stable-ID scene interactions. It builds on the 0.1.0 Filament/Vulkan rendering milestone. This source release contains no compiled binaries.

## Highlights

- Optional pinned Jolt Physics 5.4.0 module with fixed 60 Hz simulation, interpolated transforms, rigid body types, primitive and static mesh colliders, collision filters, forces, impulses, CCD, raycasts and debug bounds.
- Jolt `CharacterVirtual` first-person movement with walking, sprinting, crouching, jumping, ramp and stair handling, and a separate free-camera mode.
- Scene-serialized stable-ID interactables, camera raycast with first-hit wall occlusion, switches, controlled lights, lockable and collision-checked kinematic doors, pickup/drop, trigger events and deterministic fixed-pose replay.
- Expanded multi-room workshop with real Vulkan framebuffer captures at 1920 × 1080 and 2560 × 1440.
- A regenerated DESCENT report comparing v0.2.0 against the preserved v0.0.2 baseline, with the full v0.1.0 archive retained.

## Verification

On CachyOS Linux x86-64 with KDE Wayland, AMD Radeon RX 9070 GRE, and Mesa RADV 26.3.1-arch3.5, all six CPU/GPU Debug, Release and ASan/UBSan CMake presets passed: 12/12 CPU tests and 21/21 Vulkan tests per preset. LeakSanitizer remained enabled. The pre-existing process-scoped RADV preload was used only for the Vulkan sanitizer test process. Vulkan Core and Synchronization Validation passed in Debug and Release with ten Vulkan instances per run and no reported diagnostics. The interaction Wayland smoke presented eight frames.

DESCENT completed all 15 load/resolution configurations with three successful runs each and 45/45 actual framebuffer visibility captures. Median run-p50 full-frame deltas versus v0.0.2 range from −1.8% to +0.5% on this host. GPU timestamps were matched for 118/120 samples in each run. These figures are single-host observations, not a significance test. Separate headless Jolt scaling measurements and exact reproduction commands are in [the physics benchmark report](docs/benchmarks/physics/README.md).

## Known limitations and platform scope

- Verified only on the Linux x86-64 CachyOS/KDE Wayland host and recorded Radeon GPU/driver. Windows, XWayland and other GPUs remain unverified.
- Carrying uses guarded position updates rather than a Jolt constraint; carried momentum is not simulated and abrupt camera movement may tunnel.
- Trigger tests use player-volume overlap against axis-aligned sensor bounds rather than Jolt contact callbacks.
- The interaction prompt is shown in the window title, not a rendered HUD.
- Captures are SDR sRGB. HDR display output is not implemented. Audio and packaged-game workflows remain outside this release.
- A pre-existing RADV LeakSanitizer allocation at driver unload is documented in `PROGRESS.md`; it is not suppressed globally.

The engine is licensed under MPL-2.0. Jolt is optional and MIT-licensed; see `LICENSES/JoltPhysics.txt`, `THIRD_PARTY_NOTICES.md`, and the dependency lock. No public release has been made from this local candidate.
