# NACHTKERN Engine v0.3.0 — Spatial Audio

NACHTKERN is an early-development, pre-alpha C++23 game engine licensed under MPL-2.0. Version 0.3.0 adds an optional spatial audio system to the Linux runtime.

## Highlights

- Optional miniaudio playback and 48 kHz stereo offline rendering, with WAV, FLAC and MP3 decoding.
- Optional Steam Audio binaural HRTF, distance attenuation, direct-path occlusion and bounded room decay driven by Jolt scene geometry.
- Deterministic scene-configured audio events for material-dependent footsteps and landings, doors, switches, triggers and collision impacts.
- Spatial ventilation and machinery ambience with smooth zone transitions and persistent per-bus levels.
- Headless replay and collision-demo commands that export actual stereo WAV files with selected-variant and physics-contact CSV traces.
- Reproducible DESCENT scaling results retained alongside earlier benchmark records.

## Verification

The tested host was CachyOS x86-64 on KDE Wayland, with an AMD Radeon RX 9070 GRE, RADV Mesa 26.3.1-arch3.5, and PipeWire through its PulseAudio interface. The live smoke test opened a native Wayland Vulkan window, presented eight frames, and received audio callbacks without ring starvation. Debug and Release Vulkan validation reported no Core or Synchronization diagnostics. CPU Debug, Release and sanitizer suites passed 15/15 each; GPU Debug and Release passed 24/24 each, as did ASan/UBSan and LeakSanitizer with the documented process-local RADV preload.

The project owner completed headphone acceptance of left/right direction, listener rotation and open/closed-door audibility. DESCENT completed 45 runs across five instance counts and three display resolutions. A fresh same-day baseline pair at 10,000 instances varied by −1.74% to +0.68% in median p50 across resolutions. The older archived comparison showed larger measurement drift; no general performance improvement or regression claim is made.

## Known limits

- Verification covers only the recorded Linux x86-64 GPU, native Wayland session and PipeWire PulseAudio route. Windows, other GPUs, devices, backends and standalone ALSA/JACK/OSS/sndio playback remain unverified.
- Room response uses a six-ray enclosure estimate and parametric decay rather than measured impulse responses or full acoustic propagation.
- Collision intensity is estimated from pre-solve velocity and reduced mass. Workshop samples are generated synthetic test signals, not production recordings.
- LeakSanitizer reports a known small RADV module-unload allocation without the process-local preload. LeakSanitizer remains enabled; the finding is described in `PROGRESS.md`.
- HDR display output and packaged game builds remain unverified. NACHTKERN remains Pre-Alpha.

No compiled binaries are attached to this release.
