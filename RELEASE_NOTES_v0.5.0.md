# NACHTKERN Engine v0.5.0 — NACHTKERN Editor

**Early Development / Pre-Alpha.** This source release adds the optional native scene editor to the existing engine and v0.4.0 industrial Tech Demo. It does not include binary packages.

## Editor

- Open the existing v0.4.0 Tech Demo directly from **File → Open Tech Demo**. The editor loads its models, materials and scene lights.
- Move, rotate and scale selected entities with a live viewport update while dragging. Each completed drag is one undo step.
- Edit supported scene light properties and see the updated lighting in the viewport without reloading model assets.
- Use **Play** or F5 to enter the same isolated runtime. Stop from the play overlay or press Escape to return to the edit scene with its unsaved edits, selection and undo history intact.
- Open Scene reports validation and asset-loading errors in the editor status area and Console.

The owner personally accepted these six interactive behaviors on the native editor after hotfix commit `0d94b10`. Automated native editor and Play/Stop isolation tests also pass. See [the editor guide](docs/EDITOR.md) and [verification record](PROGRESS.md).

## Appearance and branding

- The editor uses the bundled Inter Regular font, 17 px by default, with a dynamic font atlas rasterized at native framebuffer density. The documented cause of earlier soft text was the Filagui renderer failing to advertise ImGui's dynamic texture support; scaling therefore reused its old static atlas.
- **Edit → Preferences → Appearance** provides 100%, 125%, 150%, 175% and 200% UI scale, adjustable 14–32 px font size, local persistence, immediate application and Reset to Defaults.
- The OLED theme uses `#000000` backgrounds, `#090909` panels and restrained `#B00019` accents. The official NACHTKERN logo is used in the editor and release banner.
- Current native Wayland screenshots after font hotfix: [empty editor, 2560 × 1440](docs/evidence/editor-font-refresh/empty-100-2560x1440.png) and [Tech Demo, 2560 × 1384 maximized work area](docs/evidence/editor-font-refresh/tech-demo-100-2560x1384.png). Five 100–200% UI-scale captures and measured framebuffer/font-atlas dimensions are documented in [font/DPI evidence](docs/evidence/editor-font-refresh/README.md).

## Verification

- Linux x86-64, KDE Wayland, AMD Radeon RX 9070 GRE with Mesa RADV 26.3.1, and PipeWire through PulseAudio.
- Full GPU Release CTest passed 29/29. ASan/UBSan CTest also passed 29/29 with LeakSanitizer active; the known RADV driver-unload path was avoided by process-local `LD_PRELOAD=/usr/lib/libvulkan_radeon.so`.
- Vulkan Core and Synchronization Validation reported no diagnostics: ten renderer instances plus four editor/Play instances in each of Debug and Release. The editor validation includes two Play/Stop cycles per configuration.
- All five UI scale configurations were launched and captured on native Wayland at 1× OS DPI. Framebuffer, ImGui surface and atlas measurements are recorded in the evidence README. Moving between monitors with different OS DPI factors was not verified.
- Original v0.5.0 owner-acceptance captures remain in [`docs/evidence/v050`](docs/evidence/v050/README.md); current post-font-hotfix captures are in [`docs/evidence/editor-font-refresh`](docs/evidence/editor-font-refresh/README.md).

## Known limitations

- NACHTKERN remains **Early Development / Pre-Alpha**. This release has no game binary or packaging workflow.
- Windows, XWayland, other GPU vendors and audio backends are unverified. UI scale was rendered at five values on a 1× Wayland monitor, but monitor-to-monitor OS DPI switching and non-1× framebuffer density remain unverified.
- Preferences scale/font values persist in a tested JSON roundtrip, but live mouse interaction with the Appearance controls and Reset was unavailable in the final capture session and remains pending manual acceptance.
- Scene material properties are authored in the referenced glTF/GLB assets; the editor manages scene model references rather than individual material parameters.
- Footstep and landing cues retain the owner-accepted v0.4.0 acoustic quality limitation. Further refinement is planned for v0.8.0.
