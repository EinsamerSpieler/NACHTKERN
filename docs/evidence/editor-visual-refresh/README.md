# Editor visual refresh evidence

These captures document the first OLED-theme/layout pass. They predate the later Inter 17 px font/DPI hotfix; use [the current post-font-hotfix captures and measurements](../editor-font-refresh/README.md) for the v0.5.0 cumulative release.

Both images are actual KDE Spectacle active-window captures of the native NACHTKERN Editor launched by `bash tools/run-editor.sh` on native Wayland. The captures were cropped to the maximized application window, preserving its title bar and all 2560 × 1440 pixels; no editor content was synthesized or resized.

| State | Screenshot | Runtime evidence |
|---|---|---|
| New empty scene | [editor-empty-2560x1440.png](editor-empty-2560x1440.png) | `artifacts/editor-visual-refresh-empty-maximized.log` |
| v0.4.0 industrial Tech Demo | [editor-tech-demo-2560x1440.png](editor-tech-demo-2560x1440.png) | `artifacts/editor-visual-refresh-tech-demo-maximized.log` |

The host was a KDE native Wayland session on an AMD Radeon RX 9070 GRE with RADV Mesa 26.3.1-arch3.5. The selected display mode was 2560 × 1440 at 1× scale. The editor reported SDL3 3.4.20, ImGui 1.92.5 and `logical=2560x1412 framebuffer=2560x1412 imgui=2560x1412 scale=1x1 dpi=1`; the 28-pixel difference is the native window decoration. The Tech Demo opened from `tools/run-editor.sh --tech-demo` and loaded 93 entities and 29 models with its scene-authored materials and lighting.

The blank-scene screenshot confirms the black fallback viewport background and the brand image in the window/menu bar. The Tech Demo capture confirms the imported geometry, materials, scene lighting, hierarchy, Inspector, Project browser and Console layout. The application uses native 1× font rendering at 2560 pixels; no non-1× scale-factor capture was available. Fractional and HiDPI scale factors, other GPUs and non-Linux platforms remain unverified.

The original user-supplied file `NACHTKERN Engine Logo.png` was actually a lossless WebP image with RGB pixels. It was preserved untouched. The checked-in `docs/branding/nachtkern-logo.png` is a lossless PNG re-encoding with identical decoded dimensions and pixel values, used to load the logo through SDL's PNG decoder.
