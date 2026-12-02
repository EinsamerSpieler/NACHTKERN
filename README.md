<p align="center">
  <img src="docs/branding/nachtkern-banner.png" alt="NACHTKERN Engine banner" width="100%">
</p>

# NACHTKERN Engine

NACHTKERN is a local C++23 game engine project for realistic 3D games and automated content development. Version 0.0.2 adds an EnTT world, versioned scene files, textured glTF and GLB instances, and a Vulkan reference room with interactive and automated cameras.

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

The NK-011 material gallery and industrial workshop demonstrate Filament's glTF materials, HDR environment lighting and reflections, directional shadows, SSAO, and tone mapping. See the [fixture and image verification guide](examples/pbr/README.md).

### Workshop lighting

The 0.1.0 development build adds serialized punctual lights and physical camera exposure, bloom, configurable SSAO and anti-aliasing, four quality presets, and rendering diagnostics. Use WASD and the mouse to explore the workshop on native Wayland. Press F to toggle the camera flashlight and Escape to leave.

```sh
nk=./build/gpu-release/nk
scene=examples/pbr/workshop-lighting.json
camera=71000000-0000-4000-8000-0000000000ff
"$nk" scene lighting "$scene"
"$nk" scene play "$scene" --camera "$camera"
mkdir -p artifacts
"$nk" scene render "$scene" --camera "$camera" --flashlight on --output artifacts/workshop.png --width 1920 --height 1080
```

Set lights, exposure, presets, or post-processing in the scene JSON, or apply a JSON Patch using `nk scene edit` before rendering. The `--debug-view` option selects `lit`, `base-color`, or `direct`. Use `--light-time` to capture a deterministic phase of pulsing lights. The [lighting settings and limits](docs/adr/004-lighting-controls.md) describe units and supported modes.

## DESCENT rendering benchmark

DESCENT measures Vulkan rendering scale from 9 to 50,000 visible instances at native 1080p, 1440p, and 4K. The chart shows the median p50 full frame time over independent runs. Reproduction commands, metric definitions, and the chart data are in the [benchmark documentation](docs/benchmarks/README.md).

![NACHTKERN DESCENT Vulkan scaling chart](docs/benchmarks/performance.svg)

## Project status

The roadmap, architecture, and test gates are in [docs](docs/). Selected reproducible test logs, Vulkan validation results, actual GPU captures, checksums, and raw benchmark references are preserved in [0.0.2 evidence](docs/evidence/v002/). The verified 0.0.2 scope is Linux x86-64 on the recorded AMD GPU. Windows, XWayland rendering, other GPUs, and audio remain unverified. The engine source is licensed under MPL-2.0. See [LICENSE](LICENSE) and [third-party notices](THIRD_PARTY_NOTICES.md).
