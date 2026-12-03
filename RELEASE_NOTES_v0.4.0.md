# NACHTKERN Engine v0.4.0 — Playable Tech Demo

NACHTKERN is an Early Development / Pre-Alpha C++23 game engine distributed under MPL-2.0. Version 0.4.0 adds a playable underground industrial plant to the Vulkan renderer, physics, interaction and spatial audio foundations.

## Highlights

- Explore a 24 m industrial service corridor linking a control room, lift gate, machine room, stores and an egress zone.
- Operate the interlock, gate and work-light switch; pick up and drop the equipment case.
- Original modular glTF assets use CC0 concrete, floor, steel and rust PBR maps. Filament renders Vulkan output with image-based lighting, emissive lighting, bloom, shadows and the player flashlight.
- Spatial machine and ventilation ambience, room transitions and material-specific gameplay audio events use the existing miniaudio and Steam Audio integration.
- A deterministic fixed-input replay exercises navigation and interaction. A separate plant rendering report contains 36 completed repeats across three native resolutions, four quality presets and three camera stops. This is not a rerun or replacement of historical DESCENT scaling results.

## Known issue

The owner accepted the current footsteps and landing sounds for this release with a known quality limitation: they do not yet meet the desired acoustic quality. Further refinement is deferred to v0.8.0. The issue is not claimed to be fixed in v0.4.0.

## Verification and platform scope

Release verification was performed on CachyOS x86-64 with KDE Wayland, an AMD Radeon RX 9070 GRE using RADV/Mesa 26.3.1-arch3.5, and PipeWire through PulseAudio. Vulkan captures are SDR sRGB. HDR display output, Windows, XWayland rendering, other GPUs, audio devices and backends, and packaged game deployment are unverified. RADV reports a known 128-byte CPU topology allocation on driver unload in LeakSanitizer; the project documents a per-process RADV-resident sanitizer procedure that keeps LeakSanitizer enabled.

No compiled binaries are attached to this pre-release. Build and launch instructions, controls, asset provenance, replay and evidence are in [the demo guide](examples/tech-demo/README.md) and [the v0.4.0 evidence index](docs/evidence/v040/README.md). Historical releases and DESCENT benchmark data remain preserved.
