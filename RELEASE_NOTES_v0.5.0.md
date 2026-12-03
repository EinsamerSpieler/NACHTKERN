# NACHTKERN Engine v0.5.0 — NACHTKERN Editor

**Early Development / Pre-Alpha.** This source release adds the optional native scene editor to the existing engine and v0.4.0 industrial Tech Demo. It does not include binary packages.

## Editor

- Open the existing v0.4.0 Tech Demo directly from **File → Open Tech Demo**. The editor loads its models, materials and scene lights.
- Move, rotate and scale selected entities with a live viewport update while dragging. Each completed drag is one undo step.
- Edit supported scene light properties and see the updated lighting in the viewport without reloading model assets.
- Use **Play** or F5 to enter the same isolated runtime. Stop from the play overlay or press Escape to return to the edit scene with its unsaved edits, selection and undo history intact.
- Open Scene reports validation and asset-loading errors in the editor status area and Console.

The owner personally accepted these six interactive behaviors on the native editor after hotfix commit `0d94b10`. Automated native editor and Play/Stop isolation tests also pass. See [the editor guide](docs/EDITOR.md) and [verification record](PROGRESS.md).

## Verification

- Linux x86-64, KDE Wayland, AMD Radeon RX 9070 GRE with Mesa RADV 26.3.1, and PipeWire through PulseAudio.
- Full GPU Release and ASan/UBSan CTest suites passed 28/28. LeakSanitizer was active; the RADV driver library was preloaded process-locally as documented in the verification record.
- Vulkan Core and Synchronization Validation completed on Debug and Release renderer and editor/Play paths with no Vulkan validation diagnostics. A Debug Play smoke probe had one timing-sensitive interaction failure; the isolated rerun passed, and the Release Play validation passed.
- The committed actual editor screenshots are 1440 × 900 at 1× scale. A separate 2560 × 1440 or fractional-scale screenshot comparison is not part of this verification record.
- Actual editor captures are in [`docs/evidence/v050`](docs/evidence/v050/README.md).

## Known limitations

- NACHTKERN remains **Early Development / Pre-Alpha**. This release has no game binary or packaging workflow.
- Windows, XWayland, other GPU vendors, audio backends and non-1× desktop scale factors are unverified.
- Scene material properties are authored in the referenced glTF/GLB assets; the editor manages scene model references rather than individual material parameters.
- Footstep and landing cues retain the owner-accepted v0.4.0 acoustic quality limitation. Further refinement is planned for v0.8.0.
- The current editor evidence contains native 1440 × 900 screenshots; it does not claim a 2560 × 1440 screenshot comparison.
