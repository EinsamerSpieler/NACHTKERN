<p align="center">
  <img src="docs/branding/nachtkern-banner.png" alt="NACHTKERN Engine banner" width="100%">
</p>

# NACHTKERN Engine

**Version 0.5.0 — NACHTKERN Editor** · **Early Development / Pre-Alpha**

NACHTKERN is a C++23 game engine for realistic 3D games and automated content development. Version 0.5.0 adds an optional native scene editor to the Vulkan renderer, EnTT scenes, glTF/GLB assets, Jolt Physics, spatial audio and the v0.4.0 playable industrial Tech Demo.

## NACHTKERN Editor

Build and launch the optional NACHTKERN Editor on a native Linux x86-64 Wayland session after preparing the graphics, physics and audio dependencies.

```sh
bash tools/fetch-editor.sh
cmake --preset linux-gpu-release -DNK_EDITOR=ON -DNK_PHYSICS=ON -DNK_AUDIO=ON -DNK_STEAM_AUDIO=ON
cmake --build --preset linux-gpu-release
bash tools/run-editor.sh --tech-demo
```

The editor and CLI share [scene editing commands](docs/SCENE_EDITING.md). Press F5 to play an isolated scene snapshot and Escape to return to editing. See the [editor guide](docs/EDITOR.md), [v0.5.0 release notes](RELEASE_NOTES_v0.5.0.md), and [verification record](PROGRESS.md).

| Empty editor | Loaded Tech Demo |
|---|---|
| ![NACHTKERN Editor with an empty scene](docs/evidence/editor-font-refresh/empty-100-2560x1440.png) | ![NACHTKERN Editor showing the Tech Demo](docs/evidence/editor-font-refresh/tech-demo-100-2560x1384.png) |

These are actual native Wayland captures from the current Release editor after the font/DPI hotfix, at 1× display density. The empty window capture is 2560 × 1440; the maximized Tech Demo window occupies a 2560 × 1384 KDE work area (SDL client/framebuffer 2560 × 1356). Neither image is resized. Capture provenance, font atlas dimensions and five UI scale captures are recorded in the [font/DPI evidence](docs/evidence/editor-font-refresh/README.md). The earlier owner-acceptance screenshots remain in [their original evidence set](docs/evidence/v050/README.md).

The editor uses the bundled Inter font at 17 px by default and the NACHTKERN OLED palette (`#000000` background, `#090909` panels, restrained `#B00019` accents). Under **Edit → Preferences → Appearance**, users can select 100%, 125%, 150%, 175% or 200% UI scale and set the font size. The OS DPI scale follows SDL's framebuffer metrics; changing between monitors with different OS DPI factors has not been verified. See the [editor guide](docs/EDITOR.md) for limitations and preference storage.

## Core build

Requires CMake 3.25+, Ninja, and a C++23 compiler with `std::expected`. The core and scene tools use pinned EnTT and nlohmann/json headers. They require no graphics libraries.

```sh
bash tools/fetch-world.sh
cmake --preset linux-debug
cmake --build --preset linux-debug
ctest --preset linux-debug
./build/debug/nk --version
./build/debug/nk doctor --json
```

The `linux-release` and `linux-sanitize` presets also build the core. Run `bash tools/inventory.sh` to record local host diagnostics.

## Graphics build on Linux x86-64

Requires Clang and libc++, SDL3 3.4.20, libpng 1.6+, X11 link libraries for the SDK, and a Vulkan loader and hardware driver. Running the window requires a native Wayland session. If libc++ is project-local, set `-DNK_LIBCXX_ROOT=/absolute/prefix` for a prefix with `include/c++/v1` and `lib`. The presets automatically use `.deps/libcxx/usr` when present.

```sh
bash tools/fetch-world.sh
bash tools/fetch-filament.sh
cmake --preset linux-gpu-debug
cmake --build --preset linux-gpu-debug
ctest --preset linux-gpu-debug
```

The explicit fetch verifies the pinned SDK and matching BlueVK headers. It downloads approximately 870 MiB on an empty cache. Ordinary builds and runtime operate offline. See [the dependency lock](docs/dependencies.lock.json) and [ADR-001](docs/adr/001-filament-vulkan-wayland.md).

```sh
./build/gpu-debug/nk-render window
./build/gpu-debug/nk-render window --smoke
mkdir -p artifacts
./build/gpu-debug/nk-render capture artifacts/triangle.png 640 480
```

`window --smoke` runs three native Wayland startup, resize, and close cycles. `capture` writes an RGBA8 sRGB PNG from the Filament Vulkan framebuffer without a display session. Dimensions are positive integers up to 4096. The destination directory must exist. Successful capture atomically replaces an existing output file. Exit codes are `0` for success, `1` for runtime failure, and `2` for invalid arguments.

The `linux-gpu-release` and `linux-gpu-sanitize` presets provide Release and ASan/UBSan builds. Run `bash tools/validate-vulkan.sh linux-gpu-debug` with `VK_LAYER_KHRONOS_validation` available to verify core and synchronization diagnostics. The script also accepts `linux-gpu-release`. See [PROGRESS.md](PROGRESS.md) for the owner-host sanitizer procedure and evidence.

## Reference room

```sh
nk=./build/gpu-release/nk
scene=examples/reference/scene.json
entry=60000000-0000-4000-8000-000000000011
overview=60000000-0000-4000-8000-000000000012
mkdir -p artifacts
"$nk" scene validate "$scene" --json
"$nk" scene assets "$scene"
"$nk" scene play "$scene" --camera "$entry" --fov 70
"$nk" scene render "$scene" --camera "$overview" --output artifacts/reference.png --width 960 --height 640
"$nk" benchmark "$scene" --camera "$entry" --width 960 --height 640 --warmup 30 --frames 120
```

Use WASD and the mouse in the Wayland window. Escape closes it. The scene also defines a third camera for the detail view. Perspective cameras use a vertical field of view. Orthographic cameras use `ortho_height` from the scene file. See [the sample](examples/reference/scene.json) and [the v1 schema](schemas/scene-v1.schema.json).

`nk scene new` creates an empty scene. `nk scene save` produces canonical JSON. `nk scene edit` applies a JSON Patch using add, remove, replace, test or move and saves only after validation. `nk scene erase` removes the selected subtree. Scene and external model resources use safe relative paths. `scene validate` checks the document and its model paths, while `scene assets` and `assets inspect` also import and check model contents. The milestone importer handles glTF 2.0 and GLB meshes with PNG/JPEG textures. Draco and meshopt compression are outside this milestone.

Graphics commands return JSON on stdout and send renderer diagnostics to stderr. Benchmark samples measure wall time from frame submission through GPU completion after warmup. They include CPU cost and exclude screenshot encoding. The benchmark has no window or VSync.

## PBR reference scenes

The NK-011 material gallery and industrial workshop demonstrate Filament's glTF materials, HDR environment lighting and reflections, directional shadows, SSAO, and tone mapping. The images below are actual Vulkan framebuffer readbacks from the recorded Radeon RX 9070 GRE with RADV. PNGs are SDR sRGB captures; HDR screen output is not implemented.

| Material gallery | Workshop | Flashlight view |
|---|---|---|
| [![Vulkan material gallery at 1920 by 1080](docs/evidence/v010/materials-1920x1080.png)](docs/evidence/v010/materials-2560x1440.png) | [![Vulkan workshop at 1920 by 1080](docs/evidence/v010/workshop-1920x1080.png)](docs/evidence/v010/workshop-2560x1440.png) | [![Vulkan flashlight view at 1920 by 1080](docs/evidence/v010/flashlight-1920x1080.png)](docs/evidence/v010/flashlight-2560x1440.png) |

See [the fixture and image verification guide](examples/pbr/README.md) for reproduction and the [lighting settings and limits](docs/adr/004-lighting-controls.md) for supported modes.

### Explore the workshop

The 0.1.0 rendering milestone added serialized punctual lights, physical camera exposure, bloom, configurable SSAO and anti-aliasing, four quality presets, and rendering diagnostics. The current workshop adds physics and interaction; use the commands below to explore it on the verified native Wayland host.

```sh
bash tools/run-workshop.sh
```

The script launches the first-person scene using the Release graphics build. Use WASD and the mouse; F toggles the flashlight, and Escape exits. Override the executable with `NK_BINARY=/path/to/nk`.

### Interaction workshop (NK-015)

```sh
cmake --preset linux-gpu-debug -DNK_PHYSICS=ON
cmake --build --preset linux-gpu-debug
bash tools/run-interaction.sh
```

Look at the switch or secured door and press E. The title bar shows the focused prompt and lock state. G drops a carried dynamic object. The service lever toggles its controlled light; doors check collision overlap during their kinematic motion. Triggers emit ordered Enter/Stay/Exit events. Run `build/gpu-debug/nk-interaction replay examples/pbr/workshop-physics.json examples/pbr/workshop-interaction-replay.csv 2.5` for a headless fixed-pose replay. Carried bodies check destination overlap but follow the camera by position updates rather than a Jolt constraint, so their momentum is not simulated and abrupt movement may tunnel.

### v0.4.0 industrial plant captures

These are actual Vulkan framebuffer readbacks from the recorded RX 9070 GRE host. The owner accepted the playable demo with one audio-quality limitation: footstep and landing sounds remain below the desired acoustic quality; refinement is scheduled for v0.8.0.

| Corridor | Machine room |
|---|---|
| [![Industrial plant corridor](docs/evidence/v040/corridor-1920x1080.png)](docs/evidence/v040/corridor-1920x1080.png) | [![Industrial machine room](docs/evidence/v040/machine-1920x1080.png)](docs/evidence/v040/machine-1920x1080.png) |

Actual Vulkan captures from the CachyOS/RADV test host:

![Workshop interaction scene at 1920 × 1080](docs/evidence/v020/workshop-interaction-1920x1080.png)

![Workshop interaction scene at 2560 × 1440](docs/evidence/v020/workshop-interaction-2560x1440.png)

Set lights, exposure, presets, or post-processing in the scene JSON, or apply a JSON Patch using `nk scene edit` before rendering. The `--debug-view` option selects `lit`, `base-color`, or `direct`. Use `--light-time` to capture a deterministic phase of pulsing lights. The [lighting settings and limits](docs/adr/004-lighting-controls.md) describe units and supported modes.

## DESCENT rendering benchmark

DESCENT measures Vulkan rendering scale from 9 to 50,000 visible instances at native 1080p, 1440p, and 4K. The chart compares the preserved 0.0.2 baseline with three fresh 0.2.0 runs per configuration under the same settings. On the recorded host, the measured full-frame p50 changes range from −1.8% to +0.5%; these are single-host medians, not a statistical significance claim. Raw samples, screenshots, hardware details, and the complete 15-configuration comparison are versioned in the repository. See the [benchmark protocol and results](docs/benchmarks/README.md).

![NACHTKERN DESCENT Vulkan scaling comparison](docs/benchmarks/performance.svg)

Representative real Vulkan framebuffer captures from the 0.2.0 DESCENT matrix:

| 9 instances · 1080p | 1,000 instances · 1440p | 50,000 instances · 4K |
|---|---|---|
| [![9 visible model instances](docs/benchmarks/releases/v0.2.0/9-1920x1080.png)](docs/benchmarks/releases/v0.2.0/9-1920x1080.png) | [![1,000 visible model instances](docs/benchmarks/releases/v0.2.0/1000-2560x1440.png)](docs/benchmarks/releases/v0.2.0/1000-2560x1440.png) | [![50,000 visible model instances](docs/benchmarks/releases/v0.2.0/50000-3840x2160.png)](docs/benchmarks/releases/v0.2.0/50000-3840x2160.png) |

## Project status

NACHTKERN remains **Early Development / Pre-Alpha**. The v0.5.0 editor was owner-accepted and its GPU Release and ASan/UBSan suites passed on the recorded Linux x86-64 KDE Wayland host (Radeon RX 9070 GRE / Mesa RADV 26.3.1; PipeWire through PulseAudio). The accepted v0.4.0 footsteps and landing sounds remain a known quality limitation, with refinement deferred to v0.8.0. Windows, XWayland rendering, other GPUs/audio devices and backends, non-1× display scales, and game packaging remain unverified or unsupported. Validation details and the process-local RADV LeakSanitizer setup are documented in [PROGRESS.md](PROGRESS.md). Actual editor-window captures are in [v0.5.0 evidence](docs/evidence/v050/README.md). Historical releases and DESCENT records remain preserved. Read the [v0.4.0 release notes](RELEASE_NOTES_v0.4.0.md). The source is licensed under MPL-2.0; see [LICENSE](LICENSE) and [third-party notices](THIRD_PARTY_NOTICES.md).

### Spatial audio (NK-016–018)

Version 0.3.0 adds optional miniaudio playback and Steam Audio HRTF/occlusion, plus seeded audio events for material footsteps, landings, doors, switches and custom triggers. The generated industrial workshop has spatial ventilation and machine ambience, two bus-faded zones and synthetic test sounds. These samples verify the event and mixer path; they are not production recordings. Build with the documented `NK_AUDIO`, `NK_STEAM_AUDIO` and `NK_PHYSICS` options, then run:

```sh
bash tools/run-audio.sh
python3 examples/audio/workshop.py artifacts/audio-workshop
build/gpu-release/nk-audio replay artifacts/audio-workshop/workshop-audio.json \
  examples/audio/workshop-replay.csv artifacts/workshop-events.wav 4
build/gpu-release/nk-audio physics-demo artifacts/audio-workshop/workshop-audio.json \
  artifacts/workshop-impacts.wav 240
```

The replay writes an event/selected-variant CSV beside the real engine-generated stereo WAV. `physics-demo` steps a dynamic test body into the workshop floor and records its Jolt contact and resulting impact sample. Run `nk-audio set-bus SCENE ambience 0.35` to persist a bus gain. The verified audio device path is PipeWire through PulseAudio on the recorded CachyOS host. Other backends/devices remain unverified. See [Audio](docs/AUDIO.md) and [PROGRESS.md](PROGRESS.md) for measured results and limits.

## Playable Tech Demo

The standalone underground industrial plant has a 24 m service corridor, a control room, machine room, stores and an exit. Start the scene with `bash tools/run-tech-demo.sh` after building the Linux GPU Release preset with physics and spatial audio enabled. See the [demo guide](examples/tech-demo/README.md) for controls, replay and capture commands. Actual Vulkan framebuffer captures and the separate, scene-specific benchmark report are documented in [v0.4.0 evidence](docs/evidence/v040/README.md). Historical DESCENT scaling results are preserved unchanged.

## Physics development (NK-013)

```sh
bash tools/fetch-jolt.sh
cmake --preset linux-debug -DNK_PHYSICS=ON
cmake --build --preset linux-debug
ctest --preset linux-debug
mkdir -p artifacts
build/debug/nk-physics examples/physics/foundation.json 240 artifacts/physics.svg
```

The optional headless tool advances a scene at 60 Hz and can export a collider AABB projection. See [ADR-005](docs/adr/005-jolt-physics.md) for scene fields and limits. The v0.2.0 headless scaling results are in the [physics benchmark report](docs/benchmarks/physics/README.md).

### Explore the physics workshop (NK-014)

```sh
cmake --preset linux-gpu-debug -DNK_PHYSICS=ON
cmake --build --preset linux-gpu-debug
bash tools/run-physics.sh
```

WASD moves, mouse looks, Space jumps, Shift sprints, Ctrl crouches, F toggles the flashlight, and Escape exits. Try the steps along the left wall, the ramp to the right, the low clearance gate, and the two push crates near the entrance. Use `--controller free` for the original free camera. The physics controller accepts `--walk-speed`, `--sprint-speed`, `--crouch-speed` (m/s), `--max-slope` (degrees), `--sensitivity` (radians per pixel), `--fov` (degrees) and optional `--head-bob`.

Run the same input sequence headlessly with the physics build:

```sh
build/debug/nk-physics replay examples/pbr/workshop-physics.json \
  71000000-0000-4000-8000-0000000000ff examples/physics/workshop-replay.txt 144
```

See [ADR-006](docs/adr/006-character-controller.md) for the replay format and controller behavior.
