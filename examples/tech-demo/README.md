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
