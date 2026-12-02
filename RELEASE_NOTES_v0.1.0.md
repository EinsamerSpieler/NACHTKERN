# NACHTKERN Engine v0.1.0 — Realistic Rendering

**Release channel:** Pre-Alpha / Early Development

**License:** MPL-2.0

**Platforms verified:** CachyOS x86-64, native KDE Wayland, Vulkan on AMD Radeon RX 9070 GRE with Mesa RADV 26.3.1-arch3.5. Other GPUs, Windows and XWayland rendering are unverified.

NACHTKERN 0.1.0 adds a PBR rendering foundation built on the pinned Filament 1.81.0 SDK. Scenes can use textured metallic-roughness materials, image-based lighting and reflections, directional, point and spot lights, dynamic shadow maps, camera exposure, bloom, ambient occlusion, anti-aliasing and configurable quality presets. Scene files and CLI diagnostics expose the new controls. The industrial workshop supports first-person WASD and mouse input, with F toggling a camera-mounted flashlight.

The release candidate includes actual Vulkan framebuffer captures for the material gallery, workshop and flashlight view at 1920 × 1080 and 2560 × 1440. Fixed-camera image comparisons verify the observable effects of materials, lighting, shadows, exposure and post-processing on the recorded GPU. See `docs/evidence/v010/` and `PROGRESS.md` for checksums and test details.

## NACHTKERN DESCENT

The 0.0.2 baseline and 0.1.0 candidate were measured on the same host and GPU using the same Vulkan backend, Filament arenas, scenes, camera, native offscreen resolutions, warmup and frame counts. Each of the 15 configurations has three independent runs. The chart and exact comparison table use the median of each run's p50 full-frame measurement. All per-frame samples, run reports, visibility screenshots and device metadata are retained under `docs/benchmarks/releases/v0.1.0/`.

Across the 15 configurations, observed p50 deltas ranged from −1.2% to +5.1%; the +5.1% result was the 50,000-instance 1440p case. These are medians from one host and do not establish statistical significance. The complete comparison table is in `docs/benchmarks/README.md`.

See the release performance comparison in `docs/benchmarks/performance.svg`; reproduction steps and metric definitions are in `docs/benchmarks/README.md`.

## Known limitations

- This is an early Pre-Alpha engine; there is no editor, stable public API, game packaging workflow, or compatibility promise.
- HDR processing is internal. Captures and the display path are SDR sRGB; HDR monitor output is not implemented.
- Windows, XWayland, other GPU vendors and GPU models, and audio remain unverified.
- The host's RADV Vulkan driver reports a 128-byte CPU-topology allocation on driver unload under LeakSanitizer. Engine sanitizer tests preload the RADV driver per process while keeping LeakSanitizer enabled; no global sanitizer or driver setting is changed.
- Pinned Filament is a prebuilt SDK and is outside source-level sanitizer instrumentation.
- Dynamic point shadows consume six shadow faces; supported shadow configurations and lighting limits are documented in `docs/adr/004-lighting-controls.md`.

No compiled binaries are included.
