# NACHTKERN Industrial Plant

The example generates a standalone scene and its local resources. The project uses metres, Y up, and a 24 m northbound corridor. The control room is on the left before the service gate. The machine room is on the right past the gate, the stores are further down on the left, and the green egress marker is at the far end.

Build with the Linux GPU Release preset and `-DNK_PHYSICS=ON -DNK_AUDIO=ON -DNK_STEAM_AUDIO=ON`, then run `bash tools/run-tech-demo.sh` from the repository. The script generates the scene under `artifacts/tech-demo`. Set `NK_BINARY` to use a different local build and `NK_TECH_DEMO_DIR` to choose another output directory.

| Control | Action |
|---|---|
| WASD / mouse | Move / look |
| Space / Left Shift / Left Ctrl | Jump / sprint / crouch |
| E | Operate the focused switch or gate, or pick up the case |
| G | Drop the case |
| F | Toggle flashlight |
| Escape | Close window |

Operate the control room's interlock cabinet and then the service gate. The machine room has a separate work light switch. Context prompts appear in the window title. The exit sensor records arrival without closing the demo.

Geometry, material textures, room layout, tone samples and image-based lighting are original NACHTKERN assets under the project's MPL-2.0 terms. No external model, image or recording is fetched. The existing `examples/pbr/studio_ibl.ktx` was produced by `examples/pbr/generate.py` using the pinned Filament cmgen. The sound source and event fixture reuse the project’s `examples/audio` generators. The demo's SHA256SUMS inventories generated glTF, geometry buffers, textures, samples, IBL and scene metadata. Reproduce independently with `python3 examples/tech-demo/generate.py OUTPUT_DIR`.

The current scene uses Filament spot lighting, bloom, SSAO and the existing exposure and shadow controls. No volumetric fog is authored. The gate uses the existing Jolt obstruction check with the optional scene v1 `lift` field in metres. The default lift for existing scenes is one metre. The generated concrete, oxidized steel and paint materials use tiled color, normal and packed occlusion/roughness/metallic maps. The synthetic machine and ventilation samples are demonstration sounds. Final visual, gameplay and audio acceptance is reserved for the project owner.

## Replay, captures and benchmark

After building Release with graphics, physics and audio, generate the scene once with the launcher or generator. Run:

```sh
python3 examples/tech-demo/verify.py build/gpu-release/nk-demo-replay \
  artifacts/tech-demo/plant.json artifacts/tech-demo/replay
python3 tools/descent_tech_demo.py build/gpu-release/nk artifacts/tech-demo-measurements
python3 tools/descent_tech_demo_report.py artifacts/tech-demo-measurements/results.json \
  artifacts/tech-demo-measurements/performance.svg
```

The replay consumes fixed 60 Hz movement and mouse input plus E/G actions. It compares two event, position and PCM-energy traces and tests an independent push against the locked gate. Its machine work light check reads the live switch target, which controls the renderer's spot light. Physics/interaction and audio/trace CPU wall timings are separate from the renderer. The audio timer includes offline PCM rendering and trace reporting. They do not measure main-thread cost under Wayland presentation or hardware audio latency.

The render matrix is separate from historical DESCENT scaling. Each repeat samples the same three fixed camera stops in the corridor, machine room and stores with the initial scene state. There are 30 warmup and 120 sampled frames at each stop plus a separate batched throughput measurement, with three independent repeats per resolution and preset. The report uses equal frame weights at each stop and combines throughput through the harmonic mean. The short offscreen runs are distinct from the longer interactive performance target in `docs/QUALITY.md`. Filament provides imported asset counts and Vulkan heap estimates. Actual visible instance counts, submitted triangles, draw calls and interactive frame rates are unavailable here. The scene-wide authored instance and triangle counts include occluded geometry. GPU timing stats include available samples only and expose their sample count. Sampled and peak RSS are process measurements, and heap usage is a driver estimate. The emergency capture uses an explicit lights-only variant of the scene. The flashlight capture pairs with the normal corridor capture from the same camera.
