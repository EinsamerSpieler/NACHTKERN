# NK-011 PBR fixtures

The six spheres show ceramic, chrome, patterned metal and rust, emissive paint, and textured rubber. The industrial workshop includes a concrete shell, steel columns and cabinets, safety stripes, and a test vessel. The materials, textures, sphere mesh and HDR environment are original procedural fixtures. The workshop cube derives from the repository's existing reference fixture. All files are covered by MPL-2.0.

`generate.py` reproduces the fixtures with Python, Pillow and the pinned Filament SDK. Its procedural Radiance sky includes emitter values over 1.0, which cmgen prefilters into a linear HDR cubemap with diffuse irradiance metadata. The served screenshots are display-referred SDR and use a fixed physical camera exposure.

After building the graphics Release preset, run the image regression and capture script with a fresh output directory:

```sh
timeout 180 python3 tests/pbr_images.py build/gpu-release/nk artifacts/nk011/reproduction --full-size
```

The fixed cameras produce test views at 960 × 540 and reference views at 1920 × 1080 and 2560 × 1440. Each comparison uses mean absolute RGB difference in a fixed region for a single material or rendering change. Thresholds tolerate small device differences and reject an absent effect. The tests verify appearance changes, with visual quality reviewed separately. See [the rendering contract](../../docs/adr/003-scene-rendering.md) for the settings and scope.

## NK-012 workshop

`workshop-lighting.json` retains the workshop geometry and adds an inspection camera, a walkable first-person camera, localized point and spot lighting, and an emissive beacon. F toggles its configured camera flashlight in Wayland play mode. To verify lighting and export the fixed-camera captures:

```sh
timeout 180 python3 tests/lighting_images.py build/gpu-release/nk artifacts/nk012/reproduction --full-size --wayland
```

Omit `--wayland` for headless image checks. The recorded smoke test queues SDL movement, mouse and flashlight input while checking frame presentation.
