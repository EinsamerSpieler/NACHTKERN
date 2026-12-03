# Development checkpoint

NACHTKERN v0.1.0 — Realistic Rendering was published on 2026-12-02 after owner visual acceptance and explicit release approval. Release commit: `4678b989792a6b07e7f781b449b1bf2241abbac9`; annotated tag: `v0.1.0`. Historical 0.0.2 evidence is retained under `docs/evidence/v002/` and `artifacts/v002/`.

## 0.0.2 work packages

| Package | Result |
|---|---|
| NK-005 | EnTT registry with distinct transform, parent and metadata components, stable UUIDs and tested subtree deletion, cycle rejection and world-matrix composition |
| NK-006 | Version 1 JSON snapshots, deterministic UUID ordering, validated atomic save and CLI editing, with duplicate-key, schema, graph, transform and path checks |
| NK-007 | Filament gltfio imports textured glTF and GLB meshes and materials on Vulkan. glTF uses external buffer and texture resources. The GLB embeds both and includes an internal node transform. Reference geometry and textures are original procedural assets |
| NK-008 | Perspective and orthographic cameras, configurable vertical FOV, dt-based first-person movement and relative SDL mouse input. Wayland presented before and after the queued SDL keyboard/mouse probe |
| NK-009 | Two canonical model sources share geometry and texture resources across nine Filament instances. Asset diagnostics list counts and source paths. Negative tests cover missing textures, corrupt images, truncated buffers, encoded traversal and malformed GLB |
| NK-010 | JSON room with a ground plane, walls, multiple textured PBR objects, directional shadows, three camera captures and a fixed-camera frametime benchmark |

See `docs/ROADMAP.md`, `docs/ARCHITECTURE.md` and `docs/adr/002-world-and-assets.md`. The dependency lock records EnTT 3.15.0 and nlohmann/json 3.12.0 alongside the pinned Filament SDK. Asset provenance and fixture hashes are in `examples/reference/`.

## 0.0.2 verification

The host runs KDE Wayland on an AMD Radeon RX 9070 GRE with Mesa RADV 26.3.1-arch3.5. Builds used GCC 16.2.1 for the core and Clang/libc++ 23.1.5 for graphics. Build concurrency remained at four.

| Configuration | Result |
|---|---|
| Core Debug, Release and ASan/UBSan | 8/8 each |
| Vulkan Debug and Release | 17/17 each |
| Vulkan ASan/UBSan with RADV retained for each test process | 17/17 with LeakSanitizer active |
| Vulkan core and synchronization validation, Debug and Release | Active in 10 Vulkan instances per configuration. Zero validation errors and warnings |

Final builds emitted no compiler warnings. Runtime and build logs are in `artifacts/v002/linux-*-{tests,build}.log`. Vulkan validation logs are in `artifacts/v002/vulkan-validation-linux-gpu-{debug,release}.log`.

The three 960×640 Release Vulkan PNGs passed RGBA8 format, opacity and textured geometry checks. They are `artifacts/v002/{entry,overview,detail}.png`, with SHA-256 digests in `artifacts/v002/capture-sha256.txt`. The two perspective views and the orthographic overview have distinct hashes. Native presentation and asset reuse reports are in `artifacts/v002/window.json` and `artifacts/v002/assets.json`.

### DESCENT baseline

The headless Release baseline used the Entry camera at 960×640. Each of three runs discarded 30 warmup frames and recorded 120 submitted frames with GPU completion awaited after each frame. The method measures CPU wall time for the full submit-and-wait path. It excludes readback and PNG encoding. Raw samples are in `artifacts/v002/benchmark-{1,2,3}.json`.

| Run | Mean | p50 | p95 | p99 |
|---|---:|---:|---:|---:|
| 1 | 0.2188 ms | 0.2153 ms | 0.2358 ms | 0.2386 ms |
| 2 | 0.2261 ms | 0.2206 ms | 0.2566 ms | 0.2810 ms |
| 3 | 0.2230 ms | 0.2177 ms | 0.2426 ms | 0.2726 ms |

### Known RADV leak on driver unload

The unmodified graphics sanitizer run passed 10/17. All seven failures were Vulkan paths with the previously isolated RADV CPU topology allocation during unload. The standalone Vulkan reproducer again reported 128 bytes and exited 1. Its process-local RADV-retained run exited 0 with LeakSanitizer active. Engine tests used the same scoped loader variant. No global setting was changed. See `artifacts/v002/linux-gpu-sanitize-unmodified.log`, `artifacts/v002/radv-standalone-unload.log` and `artifacts/v002/radv-standalone-resident.log`. The pinned Filament SDK is prebuilt and outside source-level sanitizer instrumentation.

### Reproduce 0.0.2

```sh
export PATH="$PWD/.deps/cmake/cmake/data/bin:$PWD/.deps/ninja/usr/bin:$PATH"
bash tools/fetch-world.sh
bash tools/fetch-filament.sh
timeout 360s bash artifacts/v002/check-gate.sh
timeout 150s bash artifacts/v002/render-evidence.sh
```

The renderer adapter remains Linux-specific. World, scene and camera logic have no SDL or GPU dependency. Windows, XWayland rendering, other GPUs and audio remain unverified. NK-011 is the next planned 0.1.0 graphics task.

## Historical 0.0.1 evidence

## NK-001 — Host inventory

CachyOS x86-64, kernel 7.3.6-3-cachyos, Ryzen 7 5800X, 31 GiB reported RAM, and active KDE Wayland. XWayland is available. The primary output reported 2560×1440 at 239.88 Hz through XWayland. Native Wayland globals and the active session are recorded separately.

`vulkaninfo --summary` exited 0 and enumerated the discrete AMD Radeon RX 9070 GRE (1002:7550, GFX1201) via amdgpu and Mesa RADV 26.3.1-arch3.5. The loader and device API are 1.4.363. RADV emitted its non-conformance warning.

Evidence is in `artifacts/doctor-initial.log`, `artifacts/session.log`, and `artifacts/wayland-info.log`. Reproduce the inventory with `bash tools/inventory.sh` and `timeout 15s wayland-info > artifacts/wayland-info.log`.

## NK-002 — Core, CLI, and Git

Initialized the project's local Git repository and preserved the original tree as `artifacts/original-source.tar.gz`. GCC 16.2.1 and Clang 23.1.5 were available. CMake 3.31.6 and Ninja 1.13.2 were prepared in `.deps/` from a checksum-verified wheel and a signature-verified CachyOS package. libc++ and libc++abi 23.1.5 and Vulkan validation 1.4.363.1 came from signature-verified CachyOS packages extracted in the project. Build concurrency was capped at four.

Before integrating graphics, the original Debug, Release, and ASan/UBSan builds each passed 6/6 CTest cases on this host. The three final core builds also passed 6/6 each. See `artifacts/linux-{debug,release,sanitize}-baseline.log`, the corresponding `-final.log` files, and `artifacts/doctor-0.0.1.json`. The 18 historical Debian executions remain in `docs/evidence/initial-container/`.

## NK-003 — Filament and SDL3

Verified the official Filament v1.81.0 SDK SHA-256 against the upstream release digest. The SDK and BlueVK/Vulkan headers are pinned to commit `22c5385ad79d62893d2c49b8fa9b2c0f9112b1cc`. The compiled spike opened a 640×480 native SDL3 Wayland Vulkan swapchain on the Radeon. The graphics builds use Clang 23.1.5, libc++ 23.1.5, SDL3 3.4.20 and libpng 1.6.59. See `docs/dependencies.lock.json`, `docs/adr/001-filament-vulkan-wayland.md`, `artifacts/fetch-filament.log` and `artifacts/wayland-spike.log`.

The extracted SDK uses 255 MiB and the matching header directory uses 1.6 MiB. The clean graphics Release build exited 0 with a maximum individual child RSS of 238,648 KiB. See `artifacts/gpu-release-build-peak.log`.

## NK-004 — Triangle, presentation, and framebuffer capture

`nk-render window` presents the debug triangle through Filament Vulkan. Its smoke mode performed three startup, resize and close cycles in one process. Each cycle successfully presented at 640×480 and again at 800×520. `nk-render capture` read the GPU framebuffer with display variables unset and an invalid SDL video driver, then atomically wrote an RGBA8 sRGB PNG. The decoded images had 60,480 triangle pixels at 640×480 and 23,513 at 300×500, with the expected color corners, orientation and opaque black background. Negative tests covered invalid dimensions, a failed output rename with temporary-file cleanup, and a missing Wayland compositor.

| Final graphics check | Result |
|---|---|
| Debug | Built and passed 11/11 |
| Release | Built and passed 11/11 |
| ASan/UBSan with RADV kept loaded for the test process | Built and passed 11/11 with leak detection active |
| Default graphics ASan/UBSan on this host | 8/11. Three Vulkan tests reported a RADV CPU-topology allocation left over on driver unload |
| Vulkan validation in Debug and Release | Core and synchronization validation active in five Vulkan instances per build, including both captures and all three window cycles. Zero validation errors and warnings |

The default sanitizer failure was reproduced with a standalone Vulkan C program that only creates an instance, enumerates devices, and destroys the instance. It reports 128 bytes per unloaded driver instance. Loader address mappings and driver symbols identify `get_cpu_topology` and `_util_cpu_detect_once`. The passing test variant loads `/usr/lib/libvulkan_radeon.so` for the duration of the sanitizer process. This scope leaves LeakSanitizer enabled and avoids the RADV unload path during that check. Filament is a prebuilt SDK and is outside source-level sanitizer instrumentation. Evidence is in `artifacts/vulkan-leak-repro.c`, `artifacts/vulkan-leak-repro.log`, `artifacts/leak-module.log`, and `artifacts/linux-gpu-sanitize-unmodified.log`.

The Release CLI also produced valid PNG headers at 1×1 and 4096×64. See `artifacts/capture-boundaries.log`.

The final image and its verification are `artifacts/nachtkern-0.0.1-triangle.png` and `artifacts/capture-0.0.1-release.log`. Build and test details are in `artifacts/linux-gpu-{debug,release,sanitize}-{build,integration}.log` and `artifacts/vulkan-validation-linux-gpu-{debug,release}.log`.

## Reproduce the acceptance runs

```sh
export PATH="$PWD/.deps/cmake/cmake/data/bin:$PWD/.deps/ninja/usr/bin:$PATH"
bash tools/fetch-filament.sh
bash artifacts/check-core-gate.sh
bash artifacts/check-gpu-gate.sh
timeout 15s env -u WAYLAND_DISPLAY -u DISPLAY SDL_VIDEO_DRIVER=invalid \
  build/gpu-release/nk-render capture artifacts/nachtkern-0.0.1-triangle.png 640 480
build/gpu-release/nk_png_check artifacts/nachtkern-0.0.1-triangle.png 640 480
```

The test helper records both the default graphics sanitizer run and the CachyOS RADV test variant. To rerun just the latter, use `env LD_PRELOAD=/usr/lib/libvulkan_radeon.so ctest --preset linux-gpu-sanitize` on this workstation.

## GitHub publication preparation (2026-12-01)

- Local Git object format is SHA-1 (`git rev-parse --show-object-format`). The repository has no commits; its local branch is now `main`. No author name/email is configured, so no commit was created.
- Added the official unmodified MPL-2.0 text and SPDX identifiers for authored code/build scripts, following the owner's explicit licensing decision. Public distribution is still pending explicit publication approval.
- Reworked `.gitignore` for C++/CMake/Ninja outputs, Vulkan/Filament generated data, downloaded `.deps/`, local artifacts, editor files, and common credentials/environment files. The generated benchmark, rendered captures, and test logs were curated into `docs/evidence/v002/`; build trees and dependency binaries remain excluded.
- Added `THIRD_PARTY_NOTICES.md` and copied the upstream notices checked for pinned EnTT, nlohmann/json, Filament/cgltf/stb and listed Filament components, plus host SDL3/libpng/X11 and LLVM toolchain notices. `matc --license` was captured from the pinned SDK. This source-only inventory is not a binary SBOM; exact per-target runtime libraries and all SDK bundled notices must be rechecked before distributing binaries.
- Public file review excluded internal `AGENTS.md` and `START_CODEX.md` (these mention private project context). Historical checkout prefixes in the three initial-container test logs were replaced with `<project>`, and home-directory paths in Vulkan loader logs with `<home>`. A scan of public candidate text found no credential values or local checkout paths. Upstream copyright emails in license notices are retained as required notice content.
- No GitHub remote was configured or contacted, and nothing was published. The project still needs a configured, user-confirmed Git author identity and a reviewed first commit before push.

Public evidence contains the real 0.0.2 CTest outputs, Vulkan validation outputs, RADV sanitizer reproducer results, three actual Release Vulkan captures, their SHA-256 digests, and the three raw 120-frame benchmark runs in `docs/evidence/v002/`. The private working `artifacts/` directory remains ignored.

## DESCENT rendering scaling

The local `benchmark/descent` branch adds a deterministic Vulkan scaling matrix. It uses the engine's existing glTF renderer and the pinned Filament 1.81.0 frame history. DESCENT records serialized full frame wall time, calling thread CPU time, API endFrame-to-fence latency, raw GPU duration and a separate batched throughput measurement. Linux process RSS and peak RSS are recorded independently from the estimated device-local heap usage reported by VK_EXT_memory_budget.

The 9-cube workload is the like-for-like baseline. The original 9-instance reference room retains its separate 0.0.2 measurements. All scaling scenes reuse one mesh, material definition and texture, with 12 source triangles per placement. The framebuffer check verifies that each projected cube center differs from the empty border. Source triangles include hidden back faces and exclude counting additional passes. The largest smoke workload required larger Filament arenas, now selected only with `--descent`. The loader accepts up to 65,536 entities and 32 MiB of scene JSON.

See [the benchmark protocol](docs/benchmarks/README.md) for reproduction. Local evidence and raw samples are under `artifacts/descent/`. Source provenance includes the base Git commit, executable digest and exact measured source diff (`artifacts/descent/measured-source.patch`).

On CachyOS x86-64, Ryzen 7 5800X and Radeon RX 9070 GRE with RADV Mesa 26.3.1-arch3.5, all 15 native offscreen configurations passed. The run produced 45 independent measurements and 15 framebuffer PNGs. Each measurement used 30 warmup frames, 120 serialized samples and 120 additional throughput frames. Each run yielded 118 matched GPU timestamps. The two unavailable timestamps remain null and are excluded from GPU percentiles. The highest process peak RSS was 677,556 KiB. The highest sampled device-local usage estimate was 604,844,032 bytes. This estimate is a heap snapshot. Peak VRAM is unavailable.

| Visible cubes | Source triangles | 1080p p50 (ms) | 1440p p50 (ms) | 4K p50 (ms) |
|---:|---:|---:|---:|---:|
| 9 | 108 | 0.281 | 0.382 | 0.688 |
| 100 | 1,200 | 0.411 | 0.528 | 0.889 |
| 1,000 | 12,000 | 1.412 | 1.576 | 2.019 |
| 10,000 | 120,000 | 12.852 | 13.113 | 13.533 |
| 50,000 | 600,000 | 78.595 | 78.821 | 79.722 |

The table presents the median of the three per-run full frame p50 values. See `artifacts/descent/matrix/{results.json,results.csv,screenshot-sha256.txt}` and the per-run JSON files for complete statistics and logs. The README SVG regenerates byte for byte from the checked-in summary and the full result JSON.

Graphics Debug and Release builds passed without compiler warnings. Both passed 17/17 regression tests and Vulkan core plus synchronization validation in ten instances each. A separate 1,000-cube DESCENT smoke run passed with core and synchronization validation active for both capture and benchmark. The watchdog timeout and RSS limit were exercised with controlled child processes. The performance matrix ran with validation off to avoid instrumentation overhead.

## NK-011 PBR and environment lighting

Implemented locally on `rendering/nk-011`, based on public DESCENT merge `fd3c1dd`. The workspace had no prior rendering edits or rendering branch. The three DESCENT capture checksums passed before preservation in the separate local commit `639ebdd` on `docs/descent-checksums`.

The material gallery and industrial workshop use Filament gltfio for serialized glTF base color, metallic and roughness, normal, occlusion and emissive materials. Optional scene settings round-trip environment and sun intensity, directional shadow casting, SSAO and ACES or PBR Neutral tone mapping. An omitted settings block preserves historical scene behavior. The environment uses original procedural HDR data prefiltered by Filament cmgen. See [ADR-003](docs/adr/003-scene-rendering.md) for the bounded KTX1 profile and lighting limitations.

On CachyOS x86-64 with Radeon RX 9070 GRE and Mesa RADV 26.3.1-arch3.5:

- Core Debug, Release and sanitizer each passed 8/8. Graphics Debug, Release and sanitizer each passed 17/17. Graphics ASan/UBSan used the previously documented process-scoped RADV preload with LeakSanitizer active. No compiler warnings appeared in the final build logs.
- Vulkan Core and synchronization validation passed in ten existing Vulkan instances and 22 NK-011 instances each for Debug and Release. No validation diagnostics were reported.
- All 14 controlled image comparisons passed in Debug, Release and the scoped graphics sanitizer build. Release differences in mean absolute RGB levels include base color 33.89, normal map 15.13, material occlusion 30.02, emissive 31.12, chrome environment reflection 180.58, tone mapping 7.64, SSAO 1.74, shadows 0.88 and moving caster shadow residual 1.71. The checks also verify scene round-trip and rejection of unknown tone mapping, parent-relative environment paths and truncated cubemaps.
- Actual Release Vulkan framebuffer PNGs for both scenes at 1920 × 1080 and 2560 × 1440, with verified SHA-256, are in `artifacts/nk011/validated-release/`. The `image-checks.json` report records all thresholds and observed differences. Run logs are under `artifacts/nk011/`, with image reproduction commands in the [fixture guide](examples/pbr/README.md).

The new fixtures use one cubemap per scene and a fixed directional light and camera exposure. HDR processing is internal and captures are SDR sRGB. Image comparisons verify observable effects on the recorded GPU, with visual acceptance and other platforms pending. The 0.1.0 milestone still requires NK-012.

## NK-012 and the 0.1.0 Realistic Rendering gate

The local `rendering/nk-012` branch adds directional, point and focused spot lights using the Filament SDK. The workshop uses a pulsing amber point light, a cool overhead spotlight, directional fill and an emissive beacon. F toggles a shadow-casting camera spotlight while WASD and mouse control the first-person camera. Scene v1 now round-trips the light and quality controls along with aperture, shutter and ISO per camera. CLI diagnostics report evaluated lights, exposure and view settings. The existing glTF material path also supports the base-color inspection view. The direct-light view suppresses environment lighting.

The [lighting decision](docs/adr/004-lighting-controls.md) documents lux and lumens, the point-light shadow face cost, presets, CLI controls and debug view limits. The legacy renderer keeps its defaults when the new settings are omitted. The public DESCENT dataset, chart, screenshots and historical benchmark files were verified unchanged against `fd3c1dd`.

### Gate evidence

| Roadmap criterion | Evidence |
|---|---|
| Reference spheres and lit room rendered | Actual Vulkan readbacks of both NK-011 reference scenes and the NK-012 workshop, including the first-person flashlight view, at 1920 × 1080 and 2560 × 1440 |
| Fixed camera comparisons | NK-011 14/14 and NK-012 13/13 in each of Graphics Debug, Release and scoped Graphics ASan/UBSan |
| Material, light and shadow response | NK-011 isolates the glTF material channels, IBL, tone mapping and moved caster. NK-012 isolates directional, point and spot contributions, point and spot shadows, exposure, bloom, SSAO, FXAA, runtime time phase, camera flashlight and both debug views |
| No shader or validation diagnostics | Vulkan Core and synchronization validation passed for ten legacy processes, 22 NK-011 processes and 27 NK-012 processes per graphics build in Debug and Release. No shader failures or validation errors or warnings were observed |
| Native interactive path | Wayland SDL smoke verified movement, mouse look and F. Two frames were presented, including a frame after the input probe |

Core Debug, Release and ASan/UBSan each passed 8/8 CTest cases. Graphics Debug, Release and ASan/UBSan each passed 17/17. The graphics sanitizer used the documented per-process RADV preload. LeakSanitizer remained active. Final builds were warning-free. The local binary identifies as 0.1.0. No release or tag was created.

Measured Release mean absolute RGB differences include exposure 34.016, bloom 3.292, flashlight 2.203, point shadow 0.052 and spot shadow 0.468. See `artifacts/nk012/validated-release/image-checks.json` and `artifacts/nk012/pbr-validated-release/image-checks.json` for all comparisons and thresholds. Four workshop captures and verified SHA-256 digests are under `artifacts/nk012/validated-release/`. The logs and reproducible verification script are under `artifacts/nk012/`. The initial validation wrapper's expected NK-012 process count was corrected from 26 to 27 after counting logs with the active layer and synchronization markers.

The technical roadmap gate passed on CachyOS x86-64, Radeon RX 9070 GRE with RADV Mesa 26.3.1-arch3.5. Windows and other GPUs remain unverified. HDR processing remains internal with SDR sRGB captures. The screenshots are available for human visual review.

## v0.1.0 release candidate preparation

The verified `rendering/nk-012` commit `02f729d` fast-forwarded into `main` without conflicts; `CMakeLists.txt` and the CLI identify the engine as `0.1.0`. No functional engine source changes were needed for release preparation. Commit `4678b98` is the published v0.1.0 source state.

### DESCENT repeat and comparison

The baseline `docs/benchmarks/performance-data.json` (`0.0.2`, base commit `c59d4a4`) and legacy `docs/benchmarks/results.json` were not modified. Their SHA-256 values remain `349f49e0dd3b49601b68f33738390611d2d5f5cc03f9b6e06282fbe313e85dd8` and `e010c28f4656a346bb9352d6b05ec773e27efb9e29aed0026c2168fb8fa6afe2` respectively.

The 0.1.0 matrix was run with the same benchmark runner and settings: CachyOS x86-64, Ryzen 7 5800X, Radeon RX 9070 GRE, Mesa RADV 26.3.1-arch3.5, Vulkan, Filament 1.81.0, identical arena sizes, orthographic `block.gltf` scene, shadow light, no vsync or upscaling, 30 warmup frames and 120 measurement frames per series. The 15 native-resolution/instance configurations each passed three independent processes (45/45). Each reported the expected visible instance count. All runs had 118 matched GPU timestamps. Peak process RSS was 678,784 KiB; the highest device-local heap usage estimate was 604,844,032 bytes and is not a peak-VRAM measurement.

The 0.1.0 measured-data archive is `docs/benchmarks/releases/v0.1.0/`: JSON and CSV summaries, all 45 raw sample reports, all 15 actual Vulkan visibility screenshots, runner and chart-generator sources, exact tracked source patch, and SHA-256 manifest. The comparison SVG is reproducibly generated at `docs/benchmarks/performance.svg`; the exact median p50 results and measured changes are tabulated in `docs/benchmarks/README.md`. Observed deltas span −1.2% to +5.1%; the +5.1% cell is 50,000 instances at 2560 × 1440. These are one-host median observations, not a significance test. The complete matrix and five-workload 1080p smoke run are also retained in ignored `artifacts/descent/v010-repeat/` and `artifacts/descent/v010-smoke/`.

### Release images, entry point and regression checks

The public image evidence in `docs/evidence/v010/` contains verified SHA-256 captures of the NK-011 material gallery and workshop, and NK-012 flashlight view, at 1920 × 1080 and 2560 × 1440. They are actual Filament Vulkan framebuffer readbacks from the recorded Radeon; all are SDR sRGB. `docs/branding/nachtkern-banner.svg` is the editable banner source and regenerates the PNG banner. The standalone `tools/run-workshop.sh` checks for the 0.1.0 graphics binary and launches the workshop's first-person camera. Its `--smoke` invocation successfully opened and closed the native Wayland Vulkan window.

Final CTest regression runs completed on this integrated tree: core Debug/Release/ASan+UBSan each passed 8/8; Graphics Debug/Release/scoped ASan+UBSan each passed 17/17. LeakSanitizer remained enabled; only the previously documented per-process RADV preload was used for Graphics ASan/UBSan. Full-size Release image regressions passed NK-011 14/14 and NK-012 13/13. Their logs and the launch smoke log are under `artifacts/nk010-final/`. NK-012 had already passed Vulkan Core and synchronization validation on Debug and Release (22 NK-011 and 27 NK-012 instances per suite, zero reported diagnostics); renderer source is unchanged in this release-preparation diff, so those recorded validation runs remain applicable.

The source-only release notes are `RELEASE_NOTES_v0.1.0.md`. README banner, feature list, launch command, benchmark comparison, six screenshot links, Pre-Alpha status and unsupported-platform/display notes are current. Windows, untested GPUs, XWayland rendering and HDR display output remain unclaimed.

### Public release verification

The approved source was pushed without force to `https://github.com/EinsamerSpieler/NACHTKERN`: `main` points to `4678b989792a6b07e7f781b449b1bf2241abbac9`. The annotated `v0.1.0` tag resolves to that commit. GitHub Release `v0.1.0` is published as a Pre-Release with the English release notes and contains no binary assets: https://github.com/EinsamerSpieler/NACHTKERN/releases/tag/v0.1.0.

GitHub API verification confirmed the public README, updated PNG banner, DESCENT SVG and JSON, and all six linked material/workshop/flashlight screenshots match the corresponding local release commit blobs. The historical benchmark baseline hashes above remain unchanged. No older tags or historical benchmark data were modified.

## NK-013 physics foundation

Implemented on `physics/v0.2.0` from published 0.1.0 main. Jolt v5.4.0 is a separately enabled, pinned module. See ADR-005 for scene v1 compatibility, resource ownership, collision conventions and debug bounds. The headless fixture and tests exercise gravity, nearest ray hits, 30 Hz versus 144 Hz stepping, sleeping and wake-up, interpolated ECS pose sync, impulses, thin-wall CCD, pair masks, static triangle raycast, kinematic movement, stack stability and body recreation. Native Wayland smoke presented the physics scene using Filament. The fixture uses the original reference cube and checker as visual collider markers.

| Dynamic spheres | Ticks | Total step time (ms) | Process peak RSS (KiB) |
|---:|---:|---:|---:|
| 64 | 600 | 33.484 | 12196 |
| 256 | 600 | 63.050 | 12452 |
| 1024 | 600 | 263.607 | 12456 |

Release, one fresh process per workload on the recorded CachyOS host. Time covers fixed stepping and interpolation bookkeeping. Peak RSS includes the process and startup. Reproduction and output: `artifacts/nk013/bench.sh` and `benchmark.log`. Debug AABB projection: `artifacts/nk013/foundation.svg`.

Core Debug, Release and ASan/UBSan each passed 9/9. Graphics Debug, Release and ASan/UBSan each passed 18/18. Graphics sanitizers used the existing process-local RADV preload. Vulkan Core and synchronization validation passed in ten existing instances and the physics Wayland smoke instance, both Debug and Release, on the Radeon RX 9070 GRE with RADV Mesa 26.3.1-arch3.5. Evidence: `artifacts/nk013/`. An initial GPU sanitizer run raced a test argument update and failed the fixture argument check. Reconfiguring and rerunning passed.

## NK-014 first-person controller

Jolt CharacterVirtual now drives the optional physics camera. The workshop derivative adds static collision geometry, three steps, a walkable ramp, a low gate and dynamic crates. The original lighting fixture and free camera remain available. Run `bash tools/run-physics.sh` after building the graphics preset with `-DNK_PHYSICS=ON`. See ADR-006 for configuration, replay format and the virtual character's collision limits.

The headless tests passed wall collision, jump and landing, stair ascent, ramp support, refusal to stand under a low ceiling, standing after exit, equal straight/diagonal speed and dynamic body displacement. An initial stair assertion sampled the character during its third ascent. The final assertion checks completion of all three steps. Workshop replays at 30, 60 and 144 presentation frames per second produced byte-identical CSVs covering all 140 input ticks. Replay input and reproduction commands are linked from the README.

Core Debug, Release and ASan/UBSan each passed 10/10. Graphics Debug, Release and ASan/UBSan each passed 19/19. The graphics sanitizer used the documented process-local RADV preload. The sanitizer build also passed the physics workshop's Wayland smoke. The NK-011 and NK-012 image suites passed 14/14 and 13/13 in all three graphics builds. Vulkan Core and synchronization validation passed for ten baseline instances plus physics and free camera workshop smoke in Debug and Release. The Release image comparisons also ran with validation enabled and reported no validation diagnostics. The workstation reported native Wayland and Radeon RX 9070 GRE with RADV Mesa 26.3.1-arch3.5. Evidence and a native 1920 × 1080 Vulkan capture are in `artifacts/nk014/`.

The 0.2.0 release gate also requires NK-015. The engine version remains 0.1.0 on this branch until that gate. Historical DESCENT data and the 0.1.0 evidence are unchanged against `65595bf`. Development commits are local.

## NK-015 interaction system

Implemented on `physics/v0.2.0` as an EnTT/Jolt adapter with no new third-party dependencies. Scene v1 now serializes validated `interactable`, `trigger`, `sensor`, and controlled-light UUID data. World reads return those components; scene decode rejects missing switch/light targets. First-hit camera ray queries make all nearer physics geometry occlude the target. E activates switches/doors or picks up a dynamic interactable; G drops. Door movement uses Jolt's shape-overlap query per fixed update and stays at the last free pose when blocked. A target entity switch toggles its enabled state; scene lights may bind to that ID. Character overlap with static Jolt sensor volumes emits tick-stamped Enter/Stay/Exit events through an event sink. The workshop generator derives the three-bay scene deterministically, leaves an opening between two bays, adds a visible kinematic door, a lamp lever/control, dynamic carryable crates and a trigger. The renderer title bar displays the current prompt and lock state. `nk-interaction replay` reads fixed-pose CSV and emits stable event CSV.

The focused integration tests pass: deterministic JSON serialization, invalid/missing entity handling, blocker wall occlusion, focus without activation, locked door rejection, switch unlock, open motion, a ceiling obstruction stopping the door with an event, dynamic pickup/follow/drop, sensor Enter/Stay/Exit, event order and cleanup. The replay CTest runs the input twice and compares the event bytes. The sample replay result is versioned at `docs/evidence/v020/interaction-replay.csv`; its SHA-256 and actual Vulkan PNG capture digests are in `docs/evidence/v020/SHA256SUMS`. The captures at 1920 × 1080 and 2560 × 1440 were read back by Filament on Vulkan from the RX 9070 GRE with RADV Mesa 26.3.1-arch3.5. `tools/run-interaction.sh --smoke` opened a native Wayland swapchain, presented 8 frames, exercised the synthetic movement/mouse/flashlight probe and closed cleanly.

Final six-preset test runs after NK-015 changes: CPU Debug/Release/ASan+UBSan each passed 12/12; Vulkan Debug/Release/scoped ASan+UBSan each passed 21/21. LeakSanitizer remained enabled. The pre-existing per-process RADV preload was used only for the graphics sanitizer test runs. `tools/validate-vulkan.sh` passed on Debug and Release with Core and Synchronization validation enabled for ten Vulkan instances per run and no layer errors or warnings. Test logs are kept in ignored `artifacts/nk015/`; the validation logs are under `artifacts/`.

Limits: carrying small dynamic bodies currently follows the camera with destination-overlap and position/velocity updates; it is not a Jolt constraint and does not simulate momentum, so abrupt movement may tunnel. Trigger enter/stay/exit currently tests the player capsule against the static sensor's axis-aligned bounds rather than consuming Jolt contact callbacks. The contextual prompt is in the window title, not a rendered HUD. The included Wayland smoke verifies presentation/input plumbing; manual exploration and visual signoff remain a project-owner step. No Windows or other GPU support is claimed.

NK-015 is verified and committed separately before integrating into the v0.2.0 release candidate. The same-condition DESCENT comparison and release verification are recorded below.

## v0.2.0 local release candidate — Physics & Interaction

NK-013 through NK-015 were fast-forward integrated into local `main` from `physics/v0.2.0`; there were no conflicts and no rendering-source changes. The engine version is `0.2.0` in CMake and the CLI test. The editable SVG banner and PNG use the existing NACHTKERN identity. English release notes, README, architecture, dependency notices and roadmap describe the candidate as Early Development / Pre-Alpha. This candidate has not been pushed, tagged, published, or packaged as a binary.

### Integrated verification

On CachyOS x86-64 / KDE Wayland, AMD Ryzen 7 5800X, Radeon RX 9070 GRE with RADV Mesa 26.3.1-arch3.5:

| Preset | Result |
|---|---:|
| `linux-debug` | 12/12 passed |
| `linux-release` | 12/12 passed |
| `linux-sanitize` | 12/12 passed |
| `linux-gpu-debug` | 21/21 passed |
| `linux-gpu-release` | 21/21 passed |
| `linux-gpu-sanitize` | 21/21 passed |

The sanitizer runs used ASan/UBSan; LeakSanitizer remained enabled. The pre-existing RADV driver-unload allocation is documented in the v0.0.2 evidence. The Vulkan sanitizer used only the already documented process-scoped `/usr/lib/libvulkan_radeon.so` preload; no global suppression or driver setting was changed. Vulkan Core and Synchronization Validation each passed ten instances in both Debug and Release without validation diagnostics. `tools/run-interaction.sh --smoke` opened the native Wayland Vulkan window, presented eight frames, exercised its input probe and closed cleanly. Full preset logs are under ignored `artifacts/v020-release/`; validation logs are under `artifacts/vulkan-validation-linux-gpu-{debug,release}.log`.

### DESCENT rendering comparison

The 0.2.0 DESCENT repeat completed all 15 combinations (9, 100, 1,000, 10,000 and 50,000 instances at 1920 × 1080, 2560 × 1440 and 3840 × 2160), with three successful 120-frame runs per combination after 30 warmup frames. All 45 runs reported their expected visible instance counts. All 15 real Vulkan screenshot captures passed projected-center visibility checks. Hardware, Vulkan device/driver, Filament version, arena sizes, fixture, camera, vsync and upscaling settings matched the preserved v0.0.2 baseline; the comparison generator accepted the datasets. GPU execution timestamps matched 118/120 samples in every run. CPU-thread time, submit-to-completion time and complete frame time are separate; device-local heap usage is an estimate, and process RSS is a high-water/sample measure.

The full archive is `docs/benchmarks/releases/v0.2.0/`, with raw JSON, CSV, logs, deterministic scenes, screenshots, runner/report sources and a SHA-256 manifest. The current SVG and README compare the original v0.0.2 baseline with v0.2.0. Median run-p50 changes range from −1.8% to +0.5% on this one host; details and the exact per-cell table are in `docs/benchmarks/README.md`. The original v0.0.2 baseline remains unchanged (`performance-data.json` SHA-256 `349f49e0dd3b49601b68f33738390611d2d5f5cc03f9b6e06282fbe313e85dd8`); v0.1.0 results also remain unchanged (`results.json` SHA-256 `278a367b422c63ecb5132e406f133ff11f410c871a157cb33cde83e58257c755`). The original v0.1.0 chart is preserved at `docs/benchmarks/releases/v0.1.0/performance.svg`.

### Headless physics measurements

`docs/benchmarks/physics/releases/v0.2.0/` separately records three fresh 600-tick Release `nk-physics` runs at each of 64, 256 and 1,024 dynamic bodies (plus one static floor), with raw output, JSON, CSV, runner and fixture generator, executable and source hashes, and a checksum manifest. Median fixed-step time was 27.248 ms, 61.059 ms and 254.421 ms respectively; median peak process RSS was 21.44 MiB. This CPU-only microbenchmark excludes rendering, asset loading and player-character work; reproduction and ranges are described in `docs/benchmarks/physics/README.md`.

Actual NK-015 interaction captures and the byte-identical replay fixture remain in `docs/evidence/v020/`. Release documentation now includes v0.2.0 start commands, Vulkan scaling captures, release notes, dependency/license status and known interaction limitations. No Windows, untested GPU, HDR display, audio or packaged-game support is claimed. The final diff/checksum review passed and the local release-preparation commit is on `main`; publication remains pending the project owner's explicit approval.

## NK-016 audio foundation

Started `audio/v0.3.0` from the locally verified v0.2.0 commit `0ed3adf`. Optional miniaudio 0.11.23 uses the pinned archive and header hashes and the upstream MIT No Attribution license option. The module adds a scene-driven mixer, 48 kHz stereo device and offline paths, six buses, decoded resource sharing, independent incremental decoders, transport controls, and priority-based voice virtualization. The hardware callback consumes a fixed PCM ring. Existing graphics and physics tools remain available.

PCM/WAV assertions covered WAV, FLAC and MP3 playback, source gain, bus gain, pitch, loops, incremental streaming past EOF, mixing, priority, pause/resume, rewind, device-open failure, invalid files and source teardown. The transport check permits the short existing node-graph tail before expecting exact silence. Final CPU Debug/Release/ASan+UBSan passed 13/13 each. Graphics Debug/Release/ASan+UBSan passed 22/22 each using the existing process-local RADV preload for graphics sanitizer tests. Logs and capture are in `artifacts/nk016/`.

A three-second Release playback run used PipeWire 1.6.12 through PulseAudio. The reported device period was 768 frames (16 ms nominal at 48 kHz), the ring capacity was 2,048 frames (42.7 ms), and 566 callbacks produced zero ring starvation frames. Worst measured callback time was 870 ns for that run. Live process CPU time was 39.1 ms with 12,280 KiB peak RSS. The six-second offline export took 14.1 ms process CPU time with 12,152 KiB peak RSS. These are one-run measurements. End-to-end latency and backend underruns were not measured. Other backend/device combinations and human playback acceptance remain unverified. See `docs/AUDIO.md` for reproduction.

## NK-017 spatial audio

Native Steam Audio 4.8.1 is an optional Linux x86-64 SDK pinned to the official archive digest and verified header and library hashes. The mixer pairs the active camera with Jolt solid-collider rays, source radiation, distance gain, three-band material transmission, HRTF and optional bounded parametric room decay. The miniaudio spatializer is bypassed for the Steam path. Geometry queries run outside the mixer and the hardware callback still only consumes PCM from its fixed queue. Stereo fallback was built and rendered using a configuration with no Steam Audio dependency.

The integrated CPU Debug/Release/ASan+UBSan presets each passed 14/14. Vulkan Debug/Release/ASan+UBSan each passed 23/23, with the established process-local RADV preload for graphics sanitizer tests. LeakSanitizer remained active. Vulkan Core and synchronization validation passed all ten instances in both Debug and Release. The interactive workshop Wayland smoke presented eight frames with its `room` profile, four PulseAudio callbacks and no ring starvation.

Measured PCM on the recorded host: left-sided source L/R RMS ratio 1.65 and right-sided source R/L ratio 1.70. Rotating the listener swapped the dominant ear. Moving the source to four times the distance reduced RMS to 0.250 of the near level. The closed-door capture measured 0.094 of the open-door RMS. Moving the same kinematic Jolt door during one mix gave closed/open/reclosed RMS 0.003744, 0.039652, and 0.003830. The room profile produced a measurable post-source tail of 0.000354 RMS in the 0.33–0.60 s window. Tests also cover source directivity, simultaneous sources, teardown and fallback. Logs and actual 48 kHz stereo WAVs with hashes are in `artifacts/nk017/` and `artifacts/nk017/listening/`.

The eight-second Release workshop WAV took 125 ms total process CPU time with 30,672 KiB peak RSS. The three-second quiet playback run used 96.3 ms process CPU time and 33,292 KiB peak RSS. PulseAudio reported a 768-frame device period and the engine holds up to 2,048 ring frames. The 564 callback invocations recorded no ring starvation and a measured maximum callback duration of 540 ns. These one-run figures exclude downstream audio server and sound hardware latencies. Hardware underruns and end-to-end latency were unavailable. Steam Audio is a prebuilt dependency outside source-level sanitizer instrumentation. Windows, standalone ALSA/JACK/OSS/sndio device playback and human headphone acceptance remain unverified.

Room decay is an approximation based on six local Jolt enclosure rays, not a reconstruction of individual reflected paths, diffraction, or multi-wall propagation. The engineering checks for NK-017 passed. NK-018 and owner listening acceptance remain part of the future 0.3.0 release gate. Historical DESCENT data is unchanged.

## NK-018 ambience, footsteps and audio events

Completed on local branch `audio/v0.3.0`. Scene v1 now stores a deterministic event seed, named event definitions with relative sample variants, and spatial ambience zones. A seeded xorshift selector records its selected asset. The controller schedules distinct walk, sprint and crouch steps from distance actually travelled; landing volume follows downward velocity. Footstep, landing and collision definitions resolve by concrete, metal, wood or gravel surface, with a generic collision fallback. Doors, blocked doors, switches and authored trigger Enter/Stay/Exit names route to named events. Bus levels remain persistent scene settings and the CLI can update one. Ambient zones use a bounded box and smooth fade. Event voices are transient and return to the mixer voice pool after playback/tail. No external sound assets were added: the MPL-2.0 Python generator creates deterministic workshop ambience and material-specific step/impact test tones.

Jolt captures first solid contacts into a bounded queue only while audio events are active. It stores stable body IDs, location and a pre-solve impulse estimate; the game thread drains contacts and triggers a surface-specific sound with an eight-tick pair cooldown. Sensors and slow speculative contacts are ignored. The physics queue test verifies stable IDs and intensity. The `nk-audio physics-demo SCENE WAV TICKS` command advances a real Jolt world with a documented dynamic sphere and emits both a real mixer WAV and raw physics/event CSVs; it errors if no impact is observed.

The engine-generated demonstrations are in ignored `artifacts/nk018/`: `workshop-events-final.wav` is 48 kHz stereo float PCM, 192,000 frames, peak 0.10481, RMS 0.007368, SHA-256 `1c3aa5a39712647656125f3e8dc1b252743a480239c1b961910303ac5d98a15e`; `workshop-impacts-final.wav` is 48 kHz stereo float PCM, 192,001 frames, peak 0.00628, RMS 0.000365, SHA-256 `d21c282d6eee748da372e8561f2f29cbf0df83818ccee0b318924326935f17b5`. Two independently rendered seeded event replays and their variant manifests were byte-identical in the automated test. The captured impact occurred at tick 37 between the workshop floor ID and dynamic test-body ID; pre-solve estimated impulse was 4.16827 N·s. The manifest selected `impact-concrete-2.wav` for the concrete surface. SHA-256 values are `4cbf7b2b21229a48e0cbb34224901a5c2178ccc63d7d54e2f8b28e87cc77eada` for the event-replay CSV, `a26aca5aeddbb29e7ca97d46d25d238c601709af17d5154b4ff93acbaf943d43` for the impact event CSV, and `7b86d699e16aac968e5b8bc8ef22fea9525adce93ae526c04ec03b6cccb1b7ae` for the raw physics CSV.

The movement event test covers material/gait selection and landing. Replay CTest checks the catalog and unsafe paths, eight named event types, deterministic sample choice and WAV bytes, persisted bus gain, transient voice cleanup and a material-specific Jolt collision. `bash tools/run-audio.sh --smoke` opened the native Wayland Vulkan workshop, selected the `room` audio profile through PulseAudio/PipeWire, presented eight frames, received four audio callbacks without ring starvation, and passed its input probe. Actual device support is only observed for this host/backend.

Final post-change CPU Debug, Release and ASan/UBSan+LeakSanitizer suites passed 15/15 each. GPU Debug and Release CTest each passed 24/24. GPU ASan/UBSan and LeakSanitizer also passed 24/24 with the already documented process-scoped `/usr/lib/libvulkan_radeon.so` preload. A deliberately un-preloaded GPU run reproduced the known 128-byte RADV module-unload leak in seven Vulkan tests; LeakSanitizer was left enabled for all runs. Vulkan Core and Synchronization Validation passed ten instances each in both Debug and Release with no validation diagnostics. `artifacts/vulkan-validation-linux-gpu-{debug,release}.log` and CTest summaries under `build/*/Testing/Temporary/LastTest.log` are available in the workspace.

### v0.3.0 local release — Spatial Audio

The five-scene DESCENT matrix (9, 100, 1,000, 10,000 and 50,000 visible instances at 1080p, 1440p and 4K) was repeated under the v0.2.0 release procedure: 15 cells, 45 successful 120-frame runs, three per cell, and 15 actual Vulkan captures. A same-day fresh Release build of baseline commit `0ed3adf` was paired against the candidate at 10,000 instances. Median run p50 (baseline → candidate) was 15.339722 → 15.440898 ms at 1080p (+0.66%), 15.507351 → 15.237565 ms at 1440p (−1.74%), and 15.977418 → 16.086319 ms at 4K (+0.68%). These values show no consistent change in this paired sample, not a statistically established result. The preserved older v0.2.0 archive showed +18–21% at 10,000 instances and +3–7% at the other counts, demonstrating run-to-run/environment drift; the original benchmark data is untouched. Full raw candidate matrix, fresh baseline and screenshots are retained under ignored `artifacts/nk018/descent-candidate/` and `artifacts/nk018/descent-baseline-10000/` for review. Rendering uses no audio or contact capture in these reference scenes. Three fresh offline event-replay processes completed the 4-second/8-event WAV render in 127.5–129.6 ms wall time (median 128.6 ms), 127.0–128.7 ms process CPU (median 128.1 ms), and 35.0 MiB peak RSS (median 35.0 MiB). This measures offline demo rendering only, not device latency. The separate one-run audio/device observations are in the NK-016/017 sections above; the short final smoke's four callbacks are not a latency benchmark.

The project owner completed and accepted the headphone demonstration for left/right direction, listener rotation and open/closed-door audibility. This closes the final 0.3.0 roadmap gate. `RELEASE_NOTES_v0.3.0.md` is finalized and the existing branded SVG/PNG banner now identifies v0.3.0. CMake and the CLI report version `0.3.0`. The release work was fast-forward integrated from `audio/v0.3.0` to local `main` at `9086a59`; the follow-up publication record will identify the final tagged commit. Windows, other GPUs/devices/backends and other audio profiles remain unverified. Historical DESCENT data and all prior releases remain preserved; no compiled binaries are included.

Published to `https://github.com/EinsamerSpieler/NACHTKERN` on 2026-12-03. Annotated tag `v0.3.0` and the GitHub Pre-Release point to release commit `d2456f0cb401f19fae039b06eddd9d1750f402c2`. The release has no binary assets. GitHub verification confirmed the README, English release notes, SVG/PNG banner, performance chart, historical v0.2.0 result JSON and representative Vulkan capture are present on `main`; the tag is annotated and the release is marked Pre-Release. Historical benchmark data checksums match the previously recorded values.

### v0.1.0 workshop launch

The owner requested a separate instance from tag `v0.1.0` (`4678b98`). Its source archive exposed an existing Git ignore bug where the generic `core` pattern omitted the four local engine core sources. The isolated tagged-tree build used the existing local core files and identified as 0.1.0. It opened a native Wayland Vulkan window, presented 15,930 frames and exited normally. The archive and log are under the ignored `artifacts/v010-play.*` directory. Commit `adcb469` fixes future source exports by tracking those core files. Existing tags were preserved.

## NK-019 industrial plant

Started the 0.4.0 demo on `demo/v0.4.0` from published v0.3.0 and publication record `09e6296`. The standalone generator creates a 24 m corridor, control room, lift gate, machine room, stores, and egress, with original modular glTF geometry and PBR textures. It reuses the project-owned IBL and generated audio catalogue, configures Jolt collision and acoustic surfaces, and provides an interactive Release launcher. The optional scene v1 door lift defaults to the legacy 1 m and is tested with a 2.42 m obstruction and recovery case.

The Release scene validated, generated asset checksums matched, and five focused world, scene, character and interaction CTests passed. A native Wayland smoke presented the plant on RX 9070 GRE with RADV 26.3.1 and opened the Steam Audio room profile via PulseAudio without ring underruns in the short probe. Logs: `artifacts/tech-demo-smoke.log` and `artifacts/tech-demo-build-final.log`. NK-020 provides the full route replay and formal capture matrix. Owner acceptance remains outstanding.

## NK-020 industrial replay, captures and DESCENT

The complete fixed 60 Hz replay reaches the exit at tick 1075 and holds until tick 3600. Two runs produced identical event, pose, target-state, variant and PCM-energy traces (2,880,000 stereo PCM frames per replay). A separate 260-tick locked-door push was stopped at z = −9.57 m. The trace verifies the control-room interlock, raised gate at y = 3.59 m, machine light relay, room and exit triggers, and case pickup/drop. The dropped case produced a real Jolt-driven `impact.metal` at tick 969. The refitted gate clears its guides, queries ignore non-solid sensor volumes, and the engine filters below-threshold contact speeds. The machine relay A/B capture moved mean 8-bit luma from 78.77 to 82.52.

Filament Vulkan rendered six views at 1080p and 1440p. All 12 actual images had their expected dimensions and nonconstant pixels. The standalone benchmark completed 36 repeated runs (three per preset and resolution), sampled through 108 offscreen processes at three fixed camera stops. Median high-preset serial p50 was 0.947 / 1.273 / 2.287 ms at 1080p / 1440p / 4K. Corresponding batched throughput was 1215.2 / 857.8 / 454.6 fps. Those figures exclude presentation and gameplay. Separate 60-second offline replay totals were 60.2–60.6 ms for physics plus interaction, and 987.9–994.2 ms for audio, traces and PCM rendering. Actual visible instance and draw-call counts and interactive performance are unavailable. Evidence and methodology: `docs/evidence/v040/`. Full capture and QA logs: `artifacts/nk020/`. The initial matrix was interrupted when a concurrent Release link replaced its executable. The complete run used a copied executable identified by the digest in its metadata. Historical DESCENT data is unchanged.

Final CPU Debug, Release and sanitizer regression suites passed 15/15 each. The corresponding GPU suites passed 24/24 each. GPU sanitizer used the documented process-only RADV preload and LeakSanitizer remained active. Core and synchronization validation passed all baseline instances in GPU Debug and Release. The additional validated plant Wayland smoke presented frames, exercised the input probe and opened PulseAudio using the Steam Audio room profile with 25 callbacks and zero ring underrun frames. The new industrial replay CTest passed separately in all six configurations and covers trigger bounds, nonblocking sensors, the full route and the real collision audio. The tests cover the recorded CachyOS/RADV/PipeWire system.

The 0.4.0 candidate notes, banner, README, replay and benchmark report are prepared for project-owner review. The verified public release remains v0.3.0 at tag commit `d2456f0`. The branch reports version 0.3.0 until acceptance, with no merge into main, tag or publication. NK-020 has original scene geometry, CC0 PBR maps, CC0 door/footstep preview recordings, and generated ambience/test fixtures. Native gameplay video, volumetric fog and other platform/device coverage are not part of this evidence.


## NK-020 visual and audio polish — 2026-12-03

Completed a focused asset/material/audio pass on `demo/v0.4.0`; engine source and version identifiers are unchanged. The scene uses Poly Haven CC0 PBR maps for concrete, granular floor, steel and rust with base-color, OpenGL normal and packed AO/roughness/metallic channels. Authored surface widths now control plane and cylinder UV tiling in metres. Four large corridor modules use native 2048 × 2048 maps; 24 smaller modules use deterministic Lanczos 1024 × 1024 downsampling with tangent-space normal renormalization. No map was upscaled. Keeping the highest resolution to four separately imported glTF modules reduced the measured all-2K pilot from 1.18–1.20 GB peak process RSS / 2.22 GB estimated device-local heap to 724–739 MiB / 902–909 MB. The latter remains a relatively high resource cost: Filament imports these modular glTF assets separately and does not deduplicate their image allocations in this path. Device-local figures are RADV estimates, not direct allocator telemetry.

The glTF sampler explicitly requests linear magnification, linear-mipmap-linear minification and repeat wrapping. Inspection of pinned Filament 1.81.0 gltfio source confirmed imported min/mag/wrap fields are honored and the image upload path generates mip chains. The importer does not expose a per-import anisotropy override, so anisotropic filtering remains at its default and is not claimed. Bloom changed from 0.25 to 0.32; exposure, environment intensity, tone mapping and dark-area lighting stayed fixed. Side-by-side actual Vulkan captures use identical camera UUIDs at 2560 × 1440 for corridor, machine room and stores: `artifacts/nk-polish/before-after.jpg`. Across those paired images, 70.1–77.2% of pixels differ by more than 8/255 in at least one channel; mean absolute RGB difference is 12.7–15.3/255. Full PNGs and SHA-256 manifest are under `artifacts/nk-polish/final/captures/` and `EVIDENCE-SHA256SUMS`.

Audio diagnosis found the original low loop level came from the combined master 0.6 × ambience bus 0.65, pump source 0.72 / ventilation source 0.48, plus normal room-profile distance and HRTF attenuation from the initial camera. Updated the master to 1.05, ambience bus to 1.15 and both ambience source gains to 3.5 (within the engine's validated 0–4 range); entry/store zone gains remain deliberately lower than machine-room ambience. Room/HRTF and occlusion processing remain enabled. The native CC0 Freesound door and stone/metal footstep MP3 previews are documented with source links and SHA-256 in `examples/tech-demo/assets/audio/`. Machine hum, ventilation, wood/gravel footsteps and impact samples remain generated fixtures. The seven-event engine-mixer replay selected the real stone/metal steps and door recording. Its 48 kHz stereo float WAV measures −3.53 dBFS peak / −26.04 dBFS RMS with zero clipped samples; the 12-second ambient mix is −41.62 / −47.06 dBFS with zero clips. Before values were −18.45 / −42.65 dBFS for the event replay and −67.71 / −73.51 dBFS for ambience. Only dBFS peak/RMS were calculated; LUFS was not measured. No OS audio level was changed.

A same-host comparison against the archived NK-020 baseline used High preset, Vulkan 2560 × 1440, the same three camera UUIDs, 30 warmup + 120 sampled frames and three runs per view. Pooled 360 frame samples per view yielded p50 baseline → polished of 1.500 → 1.506 ms (corridor, +0.43%), 1.238 → 1.245 ms (machine, +0.55%) and 1.240 → 1.258 ms (stores, +1.45%). p95/p99 and all raw CPU/GPU/submission timing fields are in `artifacts/nk-polish/final/benchmark-comparison.json`, CSV and nine per-run JSONs. Means and tails varied by view; short offscreen timings are not interactive performance guarantees. All earlier DESCENT and release benchmark files remain untouched.

Verification used the existing GPU Release binaries; no C++ source changed and no build was needed. Scene v1 validation reported 93 entities valid. The complete gameplay replay matched twice, including gate lock/collision, relay, triggers and exit. Focused CTest Release regressions passed 5/5: `render_capture`, `audio_signals`, `audio_event_replay`, `spatial_audio_signals` and `industrial_demo_replay`. `tests/tech_demo_assets.py` passed across 29 glTF modules, verifying map dimensions/channels/samplers and metre-based plane/cylinder UV scales; `py_compile` passed for the changed Python tools and both source-asset checksum manifests verified. Three final screenshots rendered through Vulkan on AMD Radeon RX 9070 GRE (RADV GFX1201), Mesa 26.3.1-arch3.5. RADV emitted its existing “not a conformant Vulkan implementation” notice; this is a local hardware result and no Windows/other-GPU, anisotropy, audio-device or human post-polish acceptance claim is made. Final generated WAVs, screenshots, benchmark raw data, validation and test logs remain ignored under `artifacts/nk-polish/`. No release, tag or publication was created.

## v0.4.0 interaction and grounded-footstep hotfix — 2026-12-03

The E/E crash came from two layers treating a normal occupied-hands rejection as a fatal error: `System::pickup` returned `unexpected("hands are already occupied")`, and the interactive renderer propagated every interaction error out of its window loop. The redundant renderer-side pickup fallback also retried the same action. Interaction results now distinguish accepted and rejected gameplay actions from internal failures. E while carrying gives a short, nonfatal “Hands occupied — press G to drop” prompt, retains the held entity, and G/drop/re-pickup remains supported. Locked or disabled targets, absent switch targets, missing door setup, empty-hand G, and out-of-range/no-hit requests are reported as expected rejections. Collision-blocked kinematic doors remain a gameplay event; actual physics movement failures still propagate as engine errors.

The earlier jump-footstep fix was not complete; personal acceptance correctly exposed that its tests only checked event types on a 60 Hz replay. The actual causes were:

- The live renderer called `update_player` on every render frame and divided physical position changes by render-frame time. At native rates above 60 FPS, many frames advanced zero Jolt ticks, appeared motionless, and reset the step-distance accumulator. The deterministic replay did not have these zero-tick updates. The live path now processes movement audio only when Jolt advances, uses the fixed-tick elapsed time and physical displacement, and uses the controller's cached grounded/jumping state.
- The Tech Demo replaced both `land.*` and `footstep.*` variants with the same concrete/metal footstep MP3. A valid landing therefore sounded exactly like another step. The mixer queues up to 2,048 frames (42.7 ms at 48 kHz), so a landing recorded while grounded could reach the device callback after a buffered next jump. Landings now use the already-generated, material-specific `impact-*.wav` samples; footsteps keep the licensed MP3 samples.
- The controller accepted `OnGround` directly as a takeoff state and cleared a buffered jump every tick. It now starts a jump only from the cached grounded state produced by the previous completed Jolt update, keeps a buffered jump until takeoff, and records landing speed only after a new `ExtendedUpdate` confirms ground contact. This removes stale-support landing cues and preserves the incoming fall speed.

Temporary diagnostic hooks recorded physics ticks/state, horizontal displacement, input gait, selected event/sample and device-callback output frame, plus the engine mix PCM. The hooks were removed after capturing evidence. Before the live tick fix, `artifacts/nk-bugfix/prewalk-repro.csv` showed the native walk probe reaching tick 66 without a footstep. After the fix, the same Wayland path generated one `footstep.concrete.walk` while grounded at tick 38 and the PulseAudio callback began it at tick 40. In the repeated-jump capture, all six walking/sprint landing events selected `impact-metal-*.wav`; the log records their playback two Jolt ticks later, including after the next takeoff. No `footstep.*` event or step sample reached the callback during the airborne samples. Seven separate `impact.metal` contact events were also present; these are rigid-body collision cues, not footstep events.

The actual engine-mixer capture `artifacts/nk-bugfix/native-walk-jumps.wav` contains 527,360 stereo float frames at 48 kHz, peak 0.55405, RMS 0.02670, and zero clipped samples. The accompanying temporary event/callback trace is `native-walk-jumps.csv`; its summary and hashes are in `native-walk-jumps-summary.json`. These files are local ignored artifacts. Callback-frame timing is measured before the audio server/DAC; hardware loopback latency was not available. The final Wayland run used PulseAudio through PipeWire, reported zero ring underrun frames, and presented 2,611 Vulkan frames on Radeon RX 9070 GRE / RADV Mesa 26.3.1-arch3.5.

The updated native smoke runs the default `tools/run-tech-demo.sh` Release binary (`build/gpu-release/nk`, verified as version 0.3.0). It first produces a grounded step, then performs three walking jumps and three sprint jumps while checking airborne ticks and exactly three landing events in each phase. It also repeats E/E/G/E/G and verifies rejection, retained item, drop and empty hands. The final report recorded 300 airborne samples, three landing transitions in the final sprint phase, one pre-jump footstep, and no ring underruns. The post-commit rerun is `artifacts/nk-bugfix/committed-release-wayland-smoke.log`: 2,611 presented frames and 2,061 PulseAudio callbacks, with zero ring underrun frames. The complete GPU Debug and Release CTest suites each passed 25/25, including 120 Hz rendering against the 60 Hz physics clock, repeated walking/sprint jumps, audio-sample identity, interaction replay and the full `industrial_demo_replay`; their logs are `artifacts/nk-bugfix/final-gpu-{debug,release}-ctest.log`. LeakSanitizer and Vulkan validation were not rerun because this focused change did not alter allocation or Vulkan code. The run did not change engine version, historical DESCENT data, system volume, or public releases. No publication was made. Windows and other GPUs/devices remain unverified.


## v0.4.0 release verification and publication — 2026-12-03

The owner completed personal acceptance and explicitly accepted one audio-quality limitation: footstep and landing cues remain below the desired acoustic quality. Further refinement is deferred to v0.8.0. README, roadmap and release notes identify this as an open Known Issue; the release makes no claim that it is fixed. NACHTKERN remains Early Development / Pre-Alpha.

Prepared v0.4.0 from final development commit `d5108c6` on `demo/v0.4.0`, preserving its five-commit history over the published v0.3.0 mainline. Updated the CMake and CLI version checks, promoted the SVG banner candidate to the official 1680 × 900 SVG and regenerated its PNG with `rsvg-convert`; visually inspected the result. Updated README screenshots/commands, release notes, roadmap and evidence index. Historical releases and all DESCENT result files are preserved.

Final targeted verification on the recorded CachyOS x86-64 / Wayland / RADV host:

- GPU ASan/UBSan CTest: 25/25 passed. LeakSanitizer remained enabled. To work around the host's already documented RADV unload allocation, the test process alone used `LD_PRELOAD=/usr/lib/libvulkan_radeon.so`.
- Vulkan Core and Synchronization Validation: Debug and Release each passed all ten required Vulkan instances with no validation errors or warnings. Logs: `artifacts/v040-release/vulkan-validation-linux-gpu-debug.log` and `...release.log`.
- Release CLI version: `0.4.0`; `cli_version` passed 1/1. Build/test records: `artifacts/v040-release/`.
- The host currently provides SDL 3.4.22 while the repository locks SDL 3.4.20 exactly. Standard CMake configure therefore rejected the installed package. For the sanitizer and final Release build only, the local uncommitted `cmake/Filament.cmake` version constraint was temporarily relaxed to the declared 3.4.20 minimum, allowing the installed 3.4.22 package; the tracked file was restored immediately after each build. This test environment deviation is explicit, and the repository's exact dependency pin remains unchanged.

The public release is limited to tested CachyOS Linux x86-64, KDE Wayland, Radeon RX 9070 GRE with RADV Mesa 26.3.1-arch3.5, and PipeWire through PulseAudio. Windows, XWayland, other GPUs/devices/backends, HDR display output and packaged deployment remain unverified. No binaries are attached.

GitHub publication completed on 2026-12-03. `main` and annotated tag `v0.4.0` both point to release commit `9c3ab129e3fb2a74c3b4dd6844eef29ffb8b9755`. GitHub Pre-Release: https://github.com/EinsamerSpieler/NACHTKERN/releases/tag/v0.4.0. The release API confirms `prerelease=true` and zero binary assets. Public API checks verified the tagged README version and Known Issue text, official PNG banner, both representative industrial Vulkan screenshots, and the historical DESCENT SVG path. No earlier release tags or benchmark files were modified.

## NK-021 shared scene editing — 2026-12-03

`editor/v0.5.0` branches from `31abccb`. The renderer-independent `nk::world::SceneEdit` applies UUID-keyed command groups against the scene v1 codec and validates candidate scene structure, references and asset path containment before commit. Undo and redo retain canonical snapshots under a memory budget. The dirty flag follows the last successful atomic save. The CLI exposes structured results through `nk scene commands`; legacy JSON Patch and subtree erase remain available. See [Scene editing](docs/SCENE_EDITING.md).

The final native CPU Debug, Release and ASan/UBSan CTest suites each passed 17/17 with no compiler warnings, including byte comparison of CLI output against the direct editing API, grouped history, subtree deletion and restoration, invalid path and reference rejection, and the industrial demo gameplay replay. Logs are `artifacts/v050/nk021-{debug,release,sanitize}-{build,test}.log`. The existing v0.4.0 plant scene passed independent scene v1 validation with 93 entities (`artifacts/v050/nk021-demo-validate.json`).

The cached CachyOS SDL3 3.4.20 package verified with `pacman-key --verify` and was extracted under `.deps/sdl3-3.4.20` (`artifacts/v050/sdl3-pin.log`). Configure points exactly to that package with `-DSDL3_DIR="$PWD/.deps/sdl3-3.4.20/usr/lib/cmake/SDL3"`. The GPU Debug configure succeeded with the exact repository version constraint (`artifacts/v050/gpu-debug-configure.log`). The installed host package is SDL3 3.4.22.

Next is NK-022. Verify the pinned Filament ImGui integration, viewport composition and native Wayland lifecycle before advancing to NK-023. The engine version remains 0.4.0 during development.

## NK-022 native graphical editor — 2026-12-03

`NK_EDITOR=ON` builds the optional `nk-editor` using SDL3 3.4.20 and Dear ImGui 1.92.5 from the pinned Filament archive. ADR-008 records the integration. A single Filament renderer draws the scene into a sampled target and draws the interface through the native Wayland swapchain. The editor uses the shared commands for transforms, hierarchy, components and scene settings. The GUI has a resizable viewport, hierarchy, inspector, asset browser and Filament log console. See [Editor](docs/EDITOR.md).

The native `editor_native` test opens the 93-entity v0.4.0 plant scene with 29 model sources, resizes the window, picks a real renderable, applies and undoes an entity transform, and retires the window and GPU resources three times in one process. Its input probe calls the viewport picking and editing methods. The source scene hash remains identical. GPU Debug and Release passed the 26 existing tests plus the editor test. GPU ASan/UBSan passed 27/27 with LeakSanitizer enabled and the documented process-local RADV retention. Logs are `artifacts/v050/nk022-gpu-{debug,release,sanitize}-test.log` and `artifacts/v050/nk022-editor-debug-test.log`. Vulkan Core and synchronization validation passed all ten existing instances and three editor instances each in Debug and Release. Logs are `artifacts/v050/nk022-validation/` and `artifacts/v050/nk022-native-vulkan-{debug,release}.log`.

The KDE compositor screenshots are `artifacts/v050/editor-{idle,tech-demo}.png`. They show the actual Release editor windows at 1440 × 900. On the recorded native Wayland/RADV host, median RSS was 80.2 MiB empty and 426.3 MiB with the loaded demo. RADV's device-local heap usage estimate was 106.5 MiB and 804.3 MiB, respectively. Process CPU was 9.4% and 11.0% of one logical core over the 2.0–3.9 s samples, at a 60 FPS editor cap. Reports and reproduction are `artifacts/v050/editor-{idle,tech-demo}-measure.json` and `artifacts/v050/measure-editor.py`. The demo measurement covers a loaded editor viewport with no gameplay simulation.

Scene v1 visual material parameters remain authored in glTF. The inspector labels that boundary. The browser reports file and imported model metadata. Layout persistence uses native splitters. Personal editor acceptance and verification on other platforms remain pending.

The generic `core` ignore rule also hid two existing public core headers. The nested ignore exception and the existing headers are now tracked, so source exports include those build inputs. Next is NK-023. Integrate the existing runtime with an isolated scene snapshot and verify repeated Play/Stop in the editor.

## NK-023 Play mode and v0.5.0 candidate — 2026-12-03

F5 starts the existing runtime on a validated scene clone. It uses the editor's SDL window and Filament session. Escape stops the runtime, returns input to ImGui, and rebinds the editor document. Physics, interactions and audio are scoped to one Play session. The source scene, selection, command history and dirty state stay intact. See [ADR-009](docs/adr/009-editor-play-lifecycle.md).

The first editor Play probe failed to pick up the case while the standalone runtime probe passed. The Play transition now resets ImGui input state and discards queued editor mouse motion before handing the window to the runtime. Subsequent Debug, Release, sanitizer and Vulkan-validation probes passed. Repeated native Play/Stop verified physics mutation of the runtime copy, mouse release, PulseAudio callbacks, unchanged saved bytes and preservation of unsaved edits, selection and undo history. The longer cycle exercised carry/drop, safe occupied-hands rejection, walking and sprint jumps and grounded audio. The existing deterministic industrial replay independently verified gate opening and collision, the work light relay, room and exit triggers, and sound events on the same gameplay systems.

The final GPU Debug, Release and ASan/UBSan CTest suites each passed **28/28**. LeakSanitizer remained enabled with the documented process-local RADV retention. The native editor and CLI saved byte-identical scenes for the verified transform. Vulkan Core and synchronization validation reported no errors or warnings across **14 instances per mode** in Debug and Release. The PBR and lighting regressions passed 14 and 13 image comparisons. The demo asset check validated the 29 glTF modules. Evidence is under `artifacts/v050/nk023-gpu-*`, `nk023-vulkan-*`, `nk023-{pbr,lighting,tech-demo-assets}.log`, and the corresponding build test outputs. See `artifacts/v050/REPRODUCE.md` for commands.

The v0.4.0 renderer also failed compilation when optional physics or audio modules were disabled. The baseline and corrected compiler results are in `artifacts/v050/nk023-v040-graphics-optional.log` and `nk023-graphics-optional-check.log`. The freshly configured editor build without physics or audio passed **19/19** tests (`nk023-editor-minimal-test.log)). The core-only editing and version subset passed **4/4**. Release linkage resolved SDL from the verified project-local **3.4.20** package (`final-host-inventory.log`).

### Final editor resource samples

| Scenario | Median process RSS | Estimated device-local Vulkan heap usage | Process CPU, one logical core |
|---|---:|---:|---:|
| Empty editor | 84.5 MiB | 106.5 MiB | 9.6% |
| Loaded Tech Demo editor viewport | 420.8 MiB | 804.3 MiB | 9.6% |
| Active Tech Demo Play interaction probe | 458.4 MiB | 812.8 MiB | 29.2% |

The two editor windows were sampled at 1440 × 900 during seconds 2.0–3.9 at a 60 FPS cap. The Play probe sampled 11.9 seconds and waits for GPU completion each presented frame. It presented 1,442 frames and received 2,265 PulseAudio callbacks with zero ring underrun frames. VRAM values are point-in-time RADV estimates, not peak values or guarantees. See `artifacts/v050/editor-{idle,tech-demo,play}-measure.json`. Final Wayland screenshots are `artifacts/v050/editor-idle.png` and `artifacts/v050/editor-tech-demo.png`. The banner candidate is `docs/branding/nachtkern-editor-v0.5.0-candidate.svg`. The candidate docs and lossless capture hashes are in `RELEASE_NOTES_v0.5.0.md` and `artifacts/v050/editor-captures-sha256.txt`.

At this checkpoint, technical tests were complete on Linux x86-64 KDE Wayland / RADV / PipeWire, but owner interaction acceptance and release approval were still pending. The later v0.5.0 release verification section below records their completion. Historical releases and DESCENT records are preserved.

## v0.5.0 editor hotfix — 2026-12-03

Personal acceptance found five interactive editor defects. This local hotfix keeps the branch on `editor/v0.5.0`; it does not promote the engine version.

### Findings and changes

- **ED-001, DPI and sharpness:** the SDL3 backend reports logical window size separately from framebuffer scale. The editor already sizes its Filament scene texture in framebuffer pixels, but did not log the resulting presentation geometry. Startup now reports logical size, physical framebuffer size, ImGui display size, framebuffer scale and display DPI. Font scale follows the actual positive SDL display scale, including fractional values, and is refreshed on SDL display-scale changes. Filagui uses its dynamic ImGui 1.92.5 font atlas and linear filtering. The current host reports 1440×900 at 1×. A 2560×1440/maximized comparison and new owner-visible screenshots could not be made in this session; perceived sharpness is therefore **not accepted or verified**.
- **ED-002, Tech Demo opening:** the scene picker was a path text field without a project-aware demo entry. The existing launcher generated and opened the scene only when invoked with `--tech-demo`. It now builds the current `nk-editor` target, prepares the demo fixture when missing, and exports its path; **File → Open Tech Demo** opens that scene directly. Open failures remain in the dialog and status/Console with the loader's asset or validation error.
- **ED-003, transform drag:** the gizmo preview changed only its overlay point, while ECS and Filament changed on mouse release. Each drag frame now writes the preview matrix directly to the existing Filament asset root using the current parent transform. The scene command/history still commits once on release; no scene import/reload occurs during the drag.
- **ED-004, light editing:** applying scene rendering settings previously reloaded the full scene. When only `rendering.lights` changes, the editor now synchronizes Filament light entities in place and preserves model imports. Light type, position, direction, color, intensity, range, control entity and shadow settings are rebuilt from the validated scene data. Other rendering-setting edits keep the prior full reload path.
- **ED-005, Play/Stop:** Play and F5 both dispatch through the existing `Editor::play` path. Its synchronous runtime loop previously offered Escape but had no visible Stop button. The editor now forwards SDL input to the same ImGui context while Play runs and draws a **Stop** button in the Filament overlay; Escape remains available. Runtime initialization errors are surfaced in the status line and Console. The existing scene clone continues to isolate runtime edits.

### Verification and remaining acceptance

The current Release editor build completed without compiler warnings. Full GPU Release CTest passed **28/28** after the hotfix changes. The first Debug run was interrupted by the user after 27 tests had passed; after work resumed, the final Debug build and full GPU CTest completed with **28/28**. The native `editor_native` test loads the 93-entity demo, presents on Wayland, resizes, picks, transforms, undoes and tears down; the Play isolation test exercises the runtime path. These tests are not mouse-driven owner acceptance. Final hotfix logs are `artifacts/v050-hotfix/{build-release,ctest-debug,ctest-editor-release}.log`.

`bash tools/run-editor.sh --tech-demo` built with `ninja: no work to do`, opened `/home/nico/Dokumente/NACHTKERN/artifacts/tech-demo/plant.json`, and presented 197 frames through SDL3 3.4.20 / ImGui 1.92.5 / Vulkan RADV on native Wayland. The recorded geometry was 1440×900 logical and physical, scale 1×, DPI 1. The log is `artifacts/v050-hotfix/startup.log`. The session exposed no controllable native application surface, so actual mouse clicks, a live transform drag, direct-menu scene open, light-image comparison, Play overlay click, five manual Play/Stop cycles, maximized 2560×1440 layout and new screenshots remain **unverified**. Do not treat automated GUI startup or the old v0.5.0 screenshots as passing those checks.

At this hotfix checkpoint, those interactive checks, version promotion and publication remained pending. The owner subsequently completed the six personal interaction checks and explicitly authorized release subject to final technical gates; see the v0.5.0 release verification section below.


## v0.5.0 release verification — 2026-12-03

The owner reported successful personal acceptance after hotfix commit `0d94b10`: sharp UI, opening the Tech Demo, immediate object transforms, light editing, Play and return to Editor. This closes the interactive acceptance gate on the owner’s native desktop. The recorded screenshots are actual KDE Spectacle captures from the editor, 1440 × 900 at 1× scale. They are documented at `docs/evidence/v050/`; no 2560 × 1440 or fractional-scale screenshot is claimed.

### Final technical gates

- ASan/UBSan CTest passed **28/28** with LeakSanitizer active (default options, `ASAN_OPTIONS` and `LSAN_OPTIONS` unset). The process-local RADV Vulkan driver preload was used for the known driver-unload allocation. Logs: `artifacts/v050-release/build-sanitize.log` and `ctest-sanitize.log`.
- On the final versioned source, Vulkan Core and Synchronization Validation completed on Debug and Release renderer plus editor/Play paths with no Vulkan validation diagnostics. Renderer/reference coverage ran ten Vulkan instances per build configuration. The final helper passed four editor Vulkan instances per configuration, including two Play/Stop cycles. A previous combined Debug editor run had a timing-sensitive interaction probe failure without a Vulkan diagnostic; the isolated rerun and final full Debug run passed. Log: `artifacts/v050-release-final/vulkan-validation.log`; detailed instance logs are under `artifacts/v050/nk023-vulkan-baseline/`.
- The Debug Play rerun recorded a live Vulkan presentation on RADV, Jolt player control and interaction probe, PulseAudio/PipeWire playback with zero ring underrun frames, and scene mutation inside the isolated runtime snapshot. Release Play validation also passed.
- Public product claims are limited to the owner-accepted UI flows and automated evidence listed above. Remaining limits include Linux native Wayland only, unverified other GPUs/platforms/audio backends and non-1× scale factors, glTF-authored visual material properties, and the accepted v0.4.0 footstep/landing audio quality limitation.

The release commit and publication are recorded below. The untracked user files `scene.json` and `NACHTKERN Engine Logo.png` are preserved and excluded.

### Versioned release build

After updating CMake to 0.5.0, the first Release regression run caught `tests/cli.cmake` still asserting `0.4.0`. The expectation was updated to `0.5.0`; the complete Release CTest then passed **28/28**, as did the complete ASan/UBSan CTest with LeakSanitizer active (**28/28**). `build/gpu-release/nk --version` printed `0.5.0`. The versioned build and test logs are in `artifacts/v050-release-final/`. Both builds completed without compiler warning/error diagnostics.

### Publication verification

- Release commit: `deb710a9768a0c845334c42569e61b7c6f55e717` (`Prepare NACHTKERN v0.5.0 editor release`), fast-forward integrated from `editor/v0.5.0` into `main` with no merge conflict.
- Annotated tag `v0.5.0` peels to release commit `deb710a9768a0c845334c42569e61b7c6f55e717`. The pushed `main` contains this release commit and the subsequent publication-verification record.
- Public GitHub Pre-Release: https://github.com/EinsamerSpieler/NACHTKERN/releases/tag/v0.5.0. GitHub API reports `isPrerelease=true`, `isDraft=false`, and zero binary assets. The publicly rendered release notes, README v0.5.0 heading and evidence index were checked against the tagged commit.
- No binaries were uploaded. `main` was pushed to `origin`; publication was verified through both GitHub API/CLI metadata and the public release page.
- Local user files `scene.json` and `NACHTKERN Engine Logo.png` remained untracked and were not uploaded. No v0.6.0 work was started.

## NACHTKERN Editor visual refresh — 2026-12-03

The editor had retained the earlier brown/red ImGui theme, generous/default control spacing, no brand treatment, and a slate-blue fallback skybox. These were the visible causes of the generic appearance and the non-black blank viewport. The refresh keeps the existing Dear ImGui, Filagui and Filament path: exact requested OLED palette, compact Noto Sans 13 px font, native SDL display-scale tracking, restrained custom toolbar icons, consistent panel headers and splitters, and logo in the title/menu bar plus the SDL window icon. The empty-scene fallback skybox is now black; scenes with their own environment such as the Tech Demo retain their scene lighting. Toolbar line art follows Feather motifs under MIT, with the attribution/license included. The supplied logo file was preserved; because it is lossless WebP data despite its `.png` name, the repo uses a pixel-identical lossless PNG re-encoding for SDL loading.

The final Release build recompiled the renderer fallback skybox and relinked the current `nk-editor` target. `tools/run-editor.sh` opened it natively under Wayland. Final logs report SDL3 3.4.20 / ImGui 1.92.5, 2560 × 1440 output, 1× scale and a matching 2560 × 1412 client framebuffer/ImGui surface (native window decoration accounts for the remaining 28 vertical pixels). The Tech Demo load reported 93 entities and 29 models. Actual KDE Spectacle captures were taken with the maximized app, cropped only to the 2560 × 1440 application window, and visually inspected: [empty editor](docs/evidence/editor-visual-refresh/editor-empty-2560x1440.png) and [loaded Tech Demo](docs/evidence/editor-visual-refresh/editor-tech-demo-2560x1440.png). Detailed capture provenance is in [the evidence README](docs/evidence/editor-visual-refresh/README.md).

After the final black-skybox adjustment, the Release `nk-editor` target rebuilt and the focused native editor/Play isolation regressions passed **2/2**. The broader editor regression suite also passed **2/2** immediately before that final one-line clear-color adjustment. Build/test logs are `artifacts/editor-visual-refresh-build-final.log` and `artifacts/editor-visual-refresh-regression-final.log`. `git diff --check` is required before the local commit. The only verified display scale is 1× on this Wayland/RADV host; fractional scaling, other GPUs and platforms remain unverified. No engine feature or version promotion was made.

## NACHTKERN Editor font and DPI refresh — 2026-12-03

The remaining small/soft type came from the pinned Filagui integration: it loaded a fixed 16 px face and created a legacy static atlas, but did not set `ImGuiBackendFlags_RendererHasTextures`. Dear ImGui 1.92.5 therefore never used Filagui's already-implemented dynamic texture upload path when font geometry was scaled. The editor now enables that renderer capability, bundles Inter Regular v4.1 under SIL OFL 1.1, sets a 17 px base size, rasterizes at SDL's current framebuffer density each frame, and keeps ImGui/UI rendering at the native swapchain dimensions independently from the 3D viewport target. Layout/style values are recomputed from base metrics when Appearance settings change to avoid cumulative scaling.

**Edit → Preferences → Appearance** now offers 100%, 125%, 150%, 175% and 200% UI scale, 14–32 px font size, immediate apply and Reset to Defaults. Values are stored in SDL's local NACHTKERN/Editor preferences directory. `editor_appearance` verifies default values, JSON persistence and validation; the screenshots show the real editor launched at each saved scale. The bundled Inter license and detailed [font-refresh evidence](docs/evidence/editor-font-refresh/README.md) are recorded; the [Editor guide](docs/EDITOR.md) documents the controls and settings behavior.

On CachyOS/KDE native Wayland with RADV, the maximized display was 2560 × 1440. SDL client size, ImGui display surface, framebuffer and Vulkan swapchain were 2560 × 1412 (28 px compositor title decoration); display/framebuffer scale and SDL DPI were 1×/1.0. Atlas sizes were 512 × 128 through 150% and 512 × 256 at 175%/200%. The viewport targets were 1834 × 1026, 1652 × 932, 1471 × 834, 1289 × 739 and 1149 × 640 at those scale values. Before/after and all five actual 2560 × 1440 window captures are in `docs/evidence/editor-font-refresh/`; corresponding launch logs are `artifacts/editor-font-refresh-{100,125,150,175,200}.log`.

The five captures establish the layout at these UI scales on one 1× monitor. This host had no native application mouse-input automation: clicking through the live Preferences controls, interactive reset/persistence, and live movement between monitors with different OS DPI factors remain **pending manual acceptance**. The physical display model/diagonal was not independently verified. Do not treat those unperformed interactions or other DPI monitors as passed.

The current Release editor and appearance-test target rebuilt without compiler diagnostics. The focused CTest selection `editor_appearance|editor_native|editor_play_isolation` passed **3/3** in 37.78 s; details are in `artifacts/editor-font-refresh-regression.log`. The launcher was exercised through `bash tools/run-editor.sh` after the rebuild and a fresh maximized native Wayland empty-editor screenshot was captured with Spectacle at 2560 × 1440. No full matrix or unrelated tests were rerun.

## Cumulative v0.5.0 release verification — 2026-12-03

The current `main` already contains `editor/v0.5.0`: the editor branch is an ancestor of main, so no additional merge commit or conflict resolution was necessary. The current source adds the committed OLED design and font/DPI fixes after the original v0.5.0 release commit. `CMakeLists.txt` reports project version 0.5.0 and the Release executable reports `0.5.0`.

- Full GPU Release CTest passed **29/29** on this source, including `editor_appearance`, native editor, industrial gameplay replay and Play isolation. Log: `artifacts/v050-release-current/ctest-release.log`.
- Full ASan/UBSan CTest passed **29/29** with LeakSanitizer active and default sanitizer options. The known RADV driver-unload leak was avoided with the process-local `LD_PRELOAD=/usr/lib/libvulkan_radeon.so`. Log: `artifacts/v050-release-current/ctest-sanitize-lsan.log`.
- Vulkan Core and Synchronization Validation produced no diagnostics. Debug and Release each covered ten renderer instances plus four editor/Play instances (two Play/Stop cycles). Logs: `artifacts/v050-release-current/vulkan-{renderer,editor}-{debug,release}.log`.
- The logo used in the editor is an exact-pixel 1254 × 1254 RGB PNG conversion of the supplied lossless WebP image (the source filename had a `.png` extension). The source was left untracked and untouched. The official SVG banner embeds this asset; the PNG banner is the rendered 1680 × 900 version. Both are referenced by the README and shown in the editor branding.
- Current native Wayland captures after the font hotfix are in `docs/evidence/editor-font-refresh/`: empty editor 2560 × 1440; Tech Demo 2560 × 1384 maximized work area with 2560 × 1356 client framebuffer. The Tech Demo startup log confirms 93 entities, 29 models and 944 presented frames. UI scale captures cover 100–200% at 1× OS DPI; they record the font atlas and viewport dimensions.
- The Appearance JSON defaults, persistence and validation test passes. The host did not provide native mouse-input automation, so live clicks on Appearance controls/Reset and interactive setting persistence remain **pending manual acceptance**. Monitor-to-monitor OS DPI changes and non-1× framebuffer density remain **unverified**. Other GPUs/backends and Windows/XWayland remain unverified. No binaries are produced.

The public `v0.5.0` annotated tag and Pre-Release already exist at commit `deb710a9768a0c845334c42569e61b7c6f55e717`. Public `main` was fast-forwarded from `6a0d009` to cumulative release candidate `42aae43`, which includes the visual refresh and font/DPI commits `9634a4c` and `8d4b065`. The GitHub Contents API verified that the public main contains the updated README, release notes, branding README/logo/SVG/PNG banner and both current post-font-hotfix screenshot paths. The existing public version tag and Pre-Release still point to the earlier source release. No tag rewrite or release replacement has been performed. Historical DESCENT data is unchanged.
