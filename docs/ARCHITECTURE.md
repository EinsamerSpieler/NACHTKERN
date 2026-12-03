# Architecture and product specification

## Scope
Local-first, offline-capable native x86-64 engine; realistic indoor 3D first, extensible to other small/medium 3D games. Non-goals before 1.0: AAA parity, open-world streaming at continent scale, multiplayer, consoles/mobile, custom shader graph, full DCC suite, marketplace, proprietary AI/cloud, ray tracing requirement, custom general-purpose scripting language. No dependency on an LLM at runtime. CLI and structured assets enable agents of any provider.

## Proposed stack and decisions
C++23, CMake/Ninja, SDL3, Filament/Vulkan, EnTT, Jolt, miniaudio + Steam Audio, Dear ImGui, glTF 2.0/GLB, JSON (nlohmann/json candidate), Catch2, Python 3 for dev tools only. Use a single pinned, tested dependency version per library; do not introduce all on day one. Filament is a renderer dependency, not an engine fork. Avoid leaking third-party types through stable public engine APIs; do not build a parallel native Vulkan renderer. Use an SDL platform adapter. First spike tests real native Wayland swapchain; Filament examples may use SDL2, so if integration fails test documented XWayland route without system tweaks, then evaluate SDL2 compatibility adapter or alternative renderer via ADR. Native Wayland is a goal, fallback must be labeled. Test headless Vulkan swapchain/readback separately. No fake screenshot capture via desktop. If both Filament paths fail, stop renderer expansion and present measured alternatives, e.g. bgfx or SDL GPU plus custom PBR (the latter increases scope).

## Layout (create only when needed)
```
CMakeLists.txt
CMakePresets.json
cmake/
engine/core/       # logging, config, clock, lifecycle, diagnostics
engine/platform/   # SDL, input, window, filesystem
engine/world/      # ECS, transforms, scene, prefabs, stable entity IDs
engine/asset/      # import, metadata, handles, cache, validation
engine/render/     # Filament integration, camera, lights, materials
engine/physics/    # Jolt adapter, collisions, character, queries
engine/interaction/# stable-ID interaction queries, doors, switches, carrying and trigger events
engine/audio/      # mixer, HRTF, occlusion, acoustics
engine/gameplay/   # gameplay API, input actions, interaction, save
editor/            # separate authoring target
apps/player/       # standalone game runtime
apps/nk/           # CLI
examples/corridor/ # distributable licensed sample
schemas/           # versioned JSON schemas
 tests/            # unit, integration, graphics, audio, replay
 tools/            # scripts, CI, packaging
 docs/             # ADR, API, guide
 artifacts/        # local ignored test evidence
```
Runtime depends on core/platform/world/asset and chosen subsystem adapters; editor and CLI reuse same operations (not GUI automation); gameplay references stable IDs and handles, no renderer/physics internals. Keep dependency direction acyclic. Use C++ source modules compiled into game executable for v1 (C++ ABI plugin portability deferred); data-driven triggers/state machines for content. Public API versioned at 1.0; no binary ABI promise.

## Interaction system (NK-015, implemented in 0.2.0)
Interactables and triggers are version-1 scene components keyed by persistent entity UUIDs. The interaction adapter casts from the active camera through Jolt and accepts only the closest collider, so intervening fixed or dynamic geometry occludes targets. Switch targets resolve after scene decode and may toggle a target entity's enabled state or a door's lock. Controlled scene lights reference a UUID through `control_entity`. Kinematic doors test the destination shape against the physics world before each short move and emit a blocked event when overlap would occur. Held dynamic props also test each requested destination against world geometry. Static primitive sensor colliders define triggers; first-person overlap emits Enter/Stay/Exit events. Replay rows are fixed camera poses plus one action per simulation tick; identical input and build are expected to produce identical ordered event rows on the same host. The window title shows the focused prompt and lock state. Carried props are moved to a camera-follow pose rather than connected by a Jolt joint, so acceleration and momentum are not simulated and abrupt camera movement can tunnel.

NK-015 is verified on the documented Linux/Vulkan host. The v0.2.0 release candidate adds no new third-party dependencies beyond the already pinned optional Jolt module. The interaction layer exposes a generic event sink and serializes stable target UUIDs. Current limits are explicit: the prompt is in the window title, trigger overlap uses the player capsule's axis-aligned bounds rather than Jolt contact callbacks, and carried items are position-updated rather than constraint-driven. Windows and other GPUs are unverified.

## Core contracts
- Right-handed, meters, +Y up, camera local -Z forward, quaternion rotations, seconds, linear RGB internally; conversions explicit at physics/audio/renderer boundaries. glTF uses compatible basis; confirm per importer. Fixed simulation step 60 Hz with bounded catch-up; render interpolation; deterministic replay within defined build/platform constraints, not guaranteed cross-platform bitwise physics.
- ECS runtime IDs separate from persistent UUIDs. Validated scene hierarchy, cycle prevention, safe deletion, parent transforms, explicit resource lifetime. Main thread owns world mutation; background jobs for import/I/O when measured, bounded queues, GPU submission per renderer requirements. Audio callback consumes prepared buffers; no scene queries in callback.
- Serialized project/scene/material/input/save formats have schema_version, stable IDs, relative paths, validated ranges. Unknown unsupported schema rejected; document migrations. Atomic save with temp+rename and backup policy; handle invalid/untrusted imports safely, prevent path traversal and oversized resource loads. No executable code from asset data.
- Source assets stay immutable; cache keyed by content hash + importer version + settings + platform; generated data separate. glTF/GLB models, PNG/JPEG and later KTX2 when verified; material baseColor/metallic/roughness/normal/AO/emissive with color-space and tangent conventions; WAV/OGG if decoder supported. Offline runtime reads packaged assets. No redistribution of assets lacking explicit rights.

## Rendering
Filament PBR, image-based lighting (HDR environment), directional/spot/point lights, shadow maps, correct exposure and tone mapping, SSAO and supported post-process. Indoor lighting: author baked indirect contribution/lightmaps only after proof of supported path; reflection probes, fog and decals similarly feature-gated. Realistic material texture scale, roughness, lighting and composition over feature count. Later investigate dynamic flashlight shadows, temporal AA, bloom, reflection methods; do not advertise Lumen/Nanite equivalence. No requirement for hardware ray tracing. Define quality settings and fixed exposure for visual regression. Offscreen render from scene camera to PNG via actual GPU readback; document color space, screenshot provenance and backend. Keep HUD optional.

## Audio

NK-016 uses the optional `nk_audio` module. EnTT holds source and listener components. A headless miniaudio engine exposes the same 48 kHz stereo mix to offline exports and to a live producer. The device callback consumes a fixed PCM ring and reports starvation. Incremental decoding and serialized game controls run outside the hardware callback. The scene and device tooling are documented in [Audio](AUDIO.md).

NK-017 adds optional native Steam Audio DSP to the mixer and uses the active first-person camera as its live listener. HRTF sources bypass miniaudio positioning. Game-side Jolt rays calculate direct occlusion, account for moving doors and estimate room decay using nearby surfaces. The producer uses the resulting three-band transmission and absorption parameters with Steam Audio's direct and parametric reflection effects. It bounds spatial voices and wet processing before rendering the next fixed PCM block. The callback remains a queue consumer. Ear response, dynamic door changes and room tails have automated PCM checks. Subjective headphone review is a separate gate for the 0.3.0 milestone. See [Audio](AUDIO.md) for profile details and approximations.

NK-018 adds a scene-serialized audio-event catalog with seeded sample variants and a generic tick/position/intensity event entry point. The first-person controller derives material footsteps from measured fixed-step motion and downward landing velocity. A bounded Jolt contact listener estimates impulse for first rigid-body contact and queues stable entity IDs; the game thread applies material routing and emits the event outside the simulation callback. Interaction callbacks route doors, switches, custom trigger event names and throttled blocked-door cues into the same mixer. Box ambience zones apply smoothed gains to their configured bus; bus levels persist in scene JSON and are editable by the `nk-audio set-bus` command. CSV audio replays use the same event path and offline mixer, emitting stereo WAV plus a selected-variant trace. Reproduction and constraints are in [Audio](AUDIO.md).

## CLI contract and planned extensions
`nk doctor --json`, `nk project init <path>`, `nk scene validate <path> --json`, `nk scene render <path> --camera <id> --output <png> --width 2560 --height 1440`, `nk scene edit <path> --patch <json>`, `nk assets import <path>`, `nk test --suite <name>`, `nk replay <recording> --json`, `nk benchmark <scene> --json`, `nk package <project> --platform <linux|windows>`. Build uses CMake before CLI exists. Operations use same services as editor, return stable exit codes and versioned structured diagnostics; no stdin/GUI required for automation, support dry-run for mutations, atomic writes, fail on invalid input. No blanket shell execution API or arbitrary network interface. Optional MCP stdio wrapper after CLI stable, project-scoped paths, schema validation, bounded requests, permission gates for destructive actions; no remote listener by default.

## Editor
Dear ImGui dockable panels only if supported by chosen pinned version: viewport, scene tree, inspector, content browser, log/profiler. Selection, transforms, undo/redo via shared commands, save/load, play/stop with snapshot isolation. Debug visualization for physics/lights/audio. Editor never required for building/running games; runtime excludes editor and dev-agent services.

## World and Assets milestone

The 0.0.2 implementation gives EnTT separate transform, parent and metadata components behind the `nk::world::World` API. A canonical UUID identifies an entity independently of the EnTT handle. API lookups return snapshots, so callers never hold ECS pointers while editing. Local transforms compose as translation × quaternion rotation × scale. World matrices compose through the ancestry. Reparenting retains the local transform. Deletion removes the entire subtree.

[Scene schema version 1](../schemas/scene-v1.schema.json) serializes complete world snapshots in UUID order. The C++ validator adds unique-ID, acyclic hierarchy, normalized quaternion, nonzero scale, finite bounds and path containment checks. Scene writes use a temporary file in the destination filesystem. Relative asset paths are interpreted from the scene file when loaded. Tools moving a scene must preserve its relative asset layout.

The scene loader, validated edit API, first-person controller and Filament scene operations are shared C++ entry points for the CLI and future editor tools. The Linux runtime groups model references by resolved asset path. Filament shares geometry and texture resources across instances of the same model and preserves its internal node hierarchy below each engine world transform. Asset-manager ownership ends before the render scene and engine are destroyed. The scene uses directional shadows, ambient irradiance and imported metallic-roughness materials.

Both camera projections use the same world pose. Perspective uses vertical field of view and orthographic uses vertical span. The first-person controller integrates planar movement in seconds and applies raw relative mouse deltas once per event poll. The offscreen benchmark samples steady-clock time across submit and GPU completion at a fixed camera with an explicit warmup. See [ADR-002](adr/002-world-and-assets.md) for implementation choices and scope.

## Realistic Rendering

Scene v1 optionally serializes environment, light sources, a camera-bound flashlight, per-camera physical exposure, and post-processing settings. The Vulkan adapter uses Filament's glTF material path, cmgen environment inputs, light components, shadow maps and view effects. CLI diagnostics report the evaluated light and view configuration, including camera exposure for frame operations. The material and direct-light debug views use the same scene assets. Legacy scene files, including the DESCENT workloads, retain their defaults when the new settings are omitted. See [ADR-003](adr/003-scene-rendering.md) and [ADR-004](adr/004-lighting-controls.md).

## Physics foundation

The optional Jolt adapter owns rigid bodies by stable entity UUID. Scene components live in EnTT. The physics adapter advances on the core fixed clock and supplies interpolated transforms to the Filament presentation path. Headless workloads and AABB diagnostics use `nk-physics`. See [ADR-005](adr/005-jolt-physics.md).

## First-person controller

The physics controller uses Jolt CharacterVirtual, a fixed tick input state and interpolated camera translation. SDL maps movement, look and stance. Filament consumes the resulting camera pose and keeps the existing flashlight path. Free camera remains available. The headless replay command drives the same character update and has no windowing dependency. See [ADR-006](adr/006-character-controller.md).

## Audio and gameplay events

The optional miniaudio module owns the device, decoders, mixer buses and fixed PCM transport ring. Game-thread commands prepare sources and controls; the device callback only copies prepared samples. Steam Audio is a separate optional producer-side DSP path. Jolt geometry queries and the bounded contact listener feed the audio event layer outside the callback. Scene v1 stores relative sample paths, deterministic event selection state, bus gains and ambience-zone descriptions. The ECS/session path turns movement, landing, interaction, trigger and collision state into named events; headless replay uses the same mixer and serializes the selected variant. See [Audio](AUDIO.md) for limitations and playback scope.

## Industrial plant evidence path

The standalone example generates reusable glTF geometry, scene v1 and its local audio resources without a renderer dependency in the generator. The optional interaction `lift` field sets the vertical clearance in metres while `travel` remains the duration in seconds. Movement and interaction ray queries ignore trigger sensors. The headless industrial replay drives the existing controller and interaction system at 60 Hz with recorded input segments, and renders audio through the normal offline mixer. It records player positions, target states, interaction events, selected audio variants and PCM energy. Separate Filament offscreen commands measure the same scene from three fixed camera stops.

## Scene authoring and editor composition

`nk_world` owns the command groups and canonical before and after snapshots. The editor and CLI submit the same commands and use the same scene v1 validation rules. Stable UUIDs identify selections and reparenting targets across rebuilds. See [Scene editing](SCENE_EDITING.md).

The optional editor owns its SDL window, ImGui context, panels and selection. Its viewport uses Filament scene attachments, native picking and the existing model import path. A Filament view renders into a sampled attachment, which the UI displays in the same Vulkan swapchain. The renderer tracks imported node ownership to resolve a hit to an engine UUID. See [ADR-008](adr/008-editor-composition.md).

During Play, the interactive runtime uses an in-memory scene clone and borrows the editor's native window and Filament session. The edit scene is rebound on Stop after runtime-owned physics and audio resources have been released. See [ADR-009](adr/009-editor-play-lifecycle.md).
