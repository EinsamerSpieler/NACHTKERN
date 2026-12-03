# NACHTKERN Engine v0.5.0 — NACHTKERN Editor

Local release candidate for owner acceptance. NACHTKERN remains Early Development / Pre-Alpha. The engine and CLI report version 0.4.0 until promotion.

## Scene authoring

- The CLI and editor share transactional scene v1 commands for entity and component edits, hierarchy changes, subtree duplication and deletion, and asset references.
- The editor supports grouped undo and redo, dirty state, and atomic Save and Save As. Scene files and asset paths retain their existing format.
- The new `nk scene commands` entry point returns structured JSON. The verified native editor and CLI produced identical saved bytes for the same transform edit.

## Native editor

- Optional C++23 editor with SDL3 3.4.20 and Dear ImGui 1.92.5. Filament renders the scene viewport and interface through the native Wayland Vulkan swapchain.
- Scene Hierarchy, Inspector, Asset Browser, and Console share a single adjustable layout. The viewport supports a perspective camera, GPU picking, local and world transform axes, snapping, and lighting and collider guides.
- Open the v0.4.0 Tech Demo with `bash tools/run-editor.sh --tech-demo`. See the [editor guide](docs/EDITOR.md) for build options, controls and asset authoring limits.

## Play mode

- Press F5 or select **Play** to run an isolated scene snapshot through the existing first-person runtime in the editor window.
- Press Escape to return to the edit scene. Play/Stop preserves saved files, unsaved edits, selection, and undo history.
- On the tested setup, Play exercised Vulkan presentation, Jolt physics, object pickup and drop, and the Steam Audio room profile through a PulseAudio device backed by PipeWire. The existing deterministic demo replay verified the full gate, light relay, room triggers and audio route.

## Verification and limits

- Linux x86-64 on KDE Wayland, an AMD Radeon RX 9070 GRE, and Mesa RADV 26.3.1-arch3.5. The GPU Debug, Release and ASan/UBSan CTest suites each passed 28 tests. A graphics and editor build with physics and audio disabled passed 19 tests.
- Vulkan Core and synchronization validation passed 14 instances each in Debug and Release, including editor and Play/Stop. Existing PBR and lighting checks passed 27 image comparisons.
- Visual material parameters remain authored in glTF. The inspector manages the scene's model references. The browser reports file and model metadata. The user-facing layout uses adjustable splitters and project-local persistence.
- Footstep and landing cues retain the accepted v0.4.0 acoustic quality limitation. Further refinement is scheduled for v0.8.0. Other platforms, GPUs, desktop scale factors and audio backends remain unverified.

See [PROGRESS.md](PROGRESS.md) for local Wayland screenshots, resource measurements, build logs, and the remaining acceptance gate. Dependency and license details are in [Dependencies](docs/DEPENDENCIES.md) and [Third-party notices](THIRD_PARTY_NOTICES.md).
