# ADR-004 Lighting controls and camera exposure

Scene v1 adds an optional `rendering.lights` list and a camera-bound `rendering.flashlight`. The loader accepts at most one directional light and 32 scene lights. An omitted list preserves the reference directional light. An empty list disables it. The scene's shadow switch gates every light. At most eight local shadow faces are allowed, including the flashlight. A point light requires six faces and a spotlight requires one. The SDK additionally applies its normal view culling and shadow allocation limits.

Light colors use linear RGB. Intensity is illuminance in lux for directional lights and luminous power in lumens for point and focused spot lights. Range and position are in meters. Spot angles are half angles in degrees. The legacy `sun_intensity` applies when the explicit light list is absent. A nonzero `pulse_hz` varies the Filament light's intensity between 25% and 100% of its configured value. Fixed frame commands evaluate this function at time zero or at `--light-time`. Play uses elapsed time and updates the camera-bound light position and direction each frame. F toggles the flashlight without key repeat.

Camera `exposure` uses aperture f-number, shutter duration in seconds and ISO. It defaults to f/8, 1/125 s, ISO 100 for legacy cameras. Bloom and SSAO use Filament post-processing. SSAO exposes radius and intensity. The two NK-011 tone curves remain available.

| Preset | AA | SSAO | Bloom strength | Shadow-map side |
|---|---|---|---:|---:|
| Low | None | Off | 0 | 512 |
| Medium | FXAA | On | 0 | 1024 |
| High | FXAA | On | 0.12 | 2048 |
| Ultra | 4× MSAA | On | 0.12 | 2048 |

Explicit fields override presets. Scene saves expand effective fields. To switch presets on a saved scene, remove the explicit overrides or replace the rendering block with a new one. `custom` preserves prior defaults. Ultra uses the SDK's MSAA mode. TAA and temporal upscaling are outside this milestone.

`scene lighting` initializes the renderer and reports the scene's lights and view settings before camera selection. Render, play and benchmark reports include the selected camera exposure and evaluated light state. Diagnosed shadow flags describe SDK caster settings. They do not count emitted or visible shadow texels. The `direct` view zeros the indirect light and disables bloom. The `base-color` view imports glTF and GLB using the SDK's unlit material path, retaining base factors, textures and alpha behavior while suppressing emissive and disabling bloom and SSAO. This display still passes through color grading. Individual normal, roughness, depth and shadow atlas views are outside the public interface.

Use the SDK light, material, and view APIs directly. An independent lighting renderer or bespoke shader family would duplicate those APIs. The renderer recomputes shadows for supported active lights and exposes a fixed light pulse for verification. The system does not provide a general light animation track or a scene editor.

The acceptance checks in `tests/lighting_images.py` exercise images and diagnostics for the light types, punctual light shadows, deterministic pulse, exposure, bloom, SSAO, AA, debug views, all presets, and native input on Wayland.
