# Editor font and native-resolution evidence

## Cause and fix

The editor previously loaded a fixed-size 16 px font and Filagui created one legacy static atlas. The pinned Filagui renderer already handles Dear ImGui's dynamic texture create/update/destroy requests, but did not advertise `ImGuiBackendFlags_RendererHasTextures`. Dear ImGui 1.92 therefore kept using the static atlas while the style changed text geometry, which resampled glyphs and made enlarged text soft. The editor now enables that renderer capability, lets Dear ImGui rebuild its atlas, bundles Inter Regular v4.1 (SIL OFL 1.1), and sets the rasterizer density from SDL's current framebuffer scale every frame. UI geometry and Filament's 3D viewport target remain separate: the UI swapchain is native resolution while the viewport target uses its own panel dimensions.

## Wayland captures

These are real KDE Spectacle active-window screenshots of `bash tools/run-editor.sh` on native Wayland, maximized on the 2560 × 1440 display at 1× OS scale. Each PNG is 2560 × 1440 RGBA and preserves the actual application window without resizing. Before/after uses the earlier editor capture as the baseline. The five after-captures were launched with the corresponding local preference values so each scale's layout was captured from the running editor.

| State | Capture |
|---|---|
| Before, 13 px Noto Sans baseline | [before-empty-2560x1440.png](before-empty-2560x1440.png) |
| After, UI 100%, empty scene | [empty-100-2560x1440.png](empty-100-2560x1440.png) |
| After, UI 100%, Tech Demo | [tech-demo-100-2560x1384.png](tech-demo-100-2560x1384.png) |
| After, UI 125% | [empty-125-2560x1440.png](empty-125-2560x1440.png) |
| After, UI 150% | [empty-150-2560x1440.png](empty-150-2560x1440.png) |
| After, UI 175% | [empty-175-2560x1440.png](empty-175-2560x1440.png) |
| After, UI 200% | [empty-200-2560x1440.png](empty-200-2560x1440.png) |

## Recorded dimensions

Host: CachyOS, KDE Plasma native Wayland, AMD Radeon RX 9070 GRE with RADV Mesa 26.3.1-arch3.5. Across the scale captures, the display mode was 2560 × 1440, SDL framebuffer, ImGui surface and Vulkan swapchain were 2560 × 1412 including the 28 px native title decoration. The later Tech Demo capture used a 2560 × 1384 maximized KDE work area (SDL client/framebuffer and ImGui surface 2560 × 1356); it was captured after the hotfix from `bash tools/run-editor.sh --tech-demo`, and the startup log reports 93 entities, 29 models, atlas 512 × 128 and 944 presented frames. Every window capture is cropped to actual opaque app-window bounds only; it is not resized. SDL window DPI is 1.0 and `DisplayFramebufferScale` is 1 × 1. The viewport render target is independently sized to its available panel area.

| UI scale | Effective font size at 17 px base | Font atlas | Viewport target on capture startup |
|---:|---:|---:|---:|
| 100% | 17 px | 512 × 128 | 1834 × 1026 |
| 125% | 21.25 px | 512 × 128 | 1652 × 932 |
| 150% | 25.5 px | 512 × 128 | 1471 × 834 |
| 175% | 29.75 px | 512 × 256 | 1289 × 739 |
| 200% | 34 px | 512 × 256 | 1149 × 640 |

Per-scale startup, swapchain and viewport measurements are in `artifacts/editor-font-refresh-{100,125,150,175,200}.log`. The 28 px title decoration is outside the SDL client framebuffer; it is compositor-rendered. The screenshots and logs verify native Wayland presentation at all five saved UI scales on this display.

## Limits

The available automation could launch the editor and capture its native Wayland window but could not inject GUI mouse input. Opening Preferences and clicking each scale/font control and Reset in the live application, and verifying persistence by changing the setting interactively, remain **pending manual visual acceptance**. The font persistence JSON roundtrip and value validation are covered by `editor_appearance`; scale appearance was inspected from the five actual application screenshots. Only a 1× OS/framebuffer DPI monitor was available for capture, so movement between physical monitors with different OS DPI factors is not claimed as visually verified. The SDL and ImGui density path reads the current framebuffer scale each frame, but that monitor-transition scenario remains pending. The physical display model/27-inch diagonal was not independently identified by the OS.
