# NACHTKERN Engine v0.3.0 — Spatial Audio (Draft)

> Pre-release candidate notes only. The project remains at version 0.2.0 until the required owner headphone acceptance is complete. This draft has not been published.

NACHTKERN remains an early-development, pre-alpha engine licensed under MPL-2.0. This candidate adds an optional spatial audio path to the established Linux runtime.

## Highlights

- Optional miniaudio device playback and 48 kHz stereo offline rendering, with WAV, FLAC and MP3 decoding.
- Optional Steam Audio binaural HRTF, distance attenuation, direct-path occlusion and bounded room decay driven by Jolt scene geometry.
- Deterministic scene-configured audio events for material-dependent footsteps and landings, doors, switches, triggers and collision impacts.
- Spatial ventilation and machinery ambience with smooth zone transitions and persistent per-bus levels.
- Headless replay and collision-demo commands that export actual stereo WAV files with selected-variant and physics-contact CSV traces.
- Reproducible DESCENT scaling results retained alongside earlier benchmark records.

## Verification

The tested host was CachyOS x86-64 on KDE Wayland, with an AMD Radeon RX 9070 GRE, RADV Mesa 26.3.1-arch3.5, and PipeWire through its PulseAudio interface. The live smoke test opened a native Wayland Vulkan window, presented eight frames, and received audio callbacks without ring starvation. Debug and Release Vulkan validation reported no Core or Synchronization diagnostics. Debug, Release and ASan/UBSan plus LeakSanitizer test suites passed with the documented process-local RADV preload.

The DESCENT matrix completed 45 runs across five instance counts and three display resolutions. A fresh same-day baseline pair at 10,000 instances varied by −1.74% to +0.68% in median p50 across the three resolutions. The older archived comparison showed larger drift, so no broad performance improvement or regression claim is made from this single host.

## Known limits

- Owner headphone acceptance of direction, head rotation and open/closed-door audibility is pending. This is a mandatory roadmap gate before version promotion.
- Only the recorded Linux x86-64 GPU, native Wayland session and PipeWire PulseAudio route were exercised. Windows, other GPUs, devices, backends and standalone ALSA/JACK/OSS/sndio playback remain unverified.
- Room response uses a six-ray enclosure estimate and parametric decay rather than measured impulse responses or full acoustic propagation.
- Collision intensity is estimated from pre-solve velocity and reduced mass. Workshop samples are generated synthetic test signals, not production recordings.
- LeakSanitizer reports a known small RADV module-unload allocation without the process-local preload. LeakSanitizer remains enabled; the finding is described in `PROGRESS.md`.
- NACHTKERN remains Pre-Alpha. This draft contains no binary assets and represents no public release.
