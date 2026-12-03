# NACHTKERN Engine v0.4.0 — Playable Tech Demo (Candidate)

NACHTKERN is an early-development, pre-alpha C++23 game engine under MPL-2.0. This release candidate introduces a standalone playable underground industrial plant.

- A 24 m service corridor connects a control room, lift gate, machine room, stores and an egress zone. Use the interlock, enter the service wing, switch on its work light, and carry or drop an equipment case.
- Original modular glTF assets use textured concrete, weathered steel, rust and paint. Filament renders the scene on Vulkan with IBL, emissive lighting, bloom, shadows and the player flashlight.
- The machine and ventilation sources use the Steam Audio room profile on supported builds, with Jolt geometry for occlusion, ambient zone transitions and seeded material-specific sounds.
- The fixed-input replay exercises navigation and interaction through the engine. A separate DESCENT report measures the plant at fixed camera stops.

Run `bash tools/run-tech-demo.sh` after building the Linux GPU Release preset with Jolt, miniaudio and Steam Audio enabled. See [the demo guide](examples/tech-demo/README.md) for controls, asset provenance and evidence commands.

Verification is limited to the recorded CachyOS x86-64, KDE Wayland, AMD Radeon RX 9070 GRE with RADV and PipeWire through PulseAudio. The scene uses synthetic demonstration sound and has no volumetric fog. The offscreen benchmark excludes presentation, physics and audio from frame samples. Owner visual, gameplay and audio acceptance is still required before release promotion.
