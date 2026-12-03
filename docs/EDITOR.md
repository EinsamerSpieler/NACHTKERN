# NACHTKERN Editor

NACHTKERN Editor v0.5.0 is an optional C++23 editor for Linux x86-64 in a native Wayland session. Prepare the graphics dependencies described in the README and extract the pinned editor sources. The owner accepted the Tech Demo open, live transform, light edit, Play, Stop and return-to-editor flows on the native UI. See the [actual screenshots and capture limits](evidence/v050/README.md).

The editor uses the NACHTKERN OLED palette: `#000000` base, `#090909` panels, `#121212` controls, `#242424` separators, `#F0F0F0` text, `#909090` secondary text, and `#B00019` as a restrained interaction accent with `#24070C` selection. The bundled Inter Regular font is licensed under SIL OFL 1.1. It is rasterized through Filagui's dynamic Dear ImGui texture path at the active framebuffer density. The default UI font is 17 px at 100%; panel headers are 18 px and secondary labels are 14 px. UI remains at native framebuffer resolution independently of the 3D viewport target.

Open **Edit → Preferences → Appearance** to select UI Scale (100%, 125%, 150%, 175% or 200%) and Font Size (14–32 px). Changes apply immediately; **Reset to Defaults** restores 100% and 17 px. Preferences are saved to SDL's local `NACHTKERN/Editor/appearance.json` preference directory. Each application recomputes style metrics from the selected values, so repeated changes do not compound scaling. The menu bar and SDL window icon use the original NACHTKERN logo. Toolbar icon artwork follows Feather motifs (MIT; see [third-party notices](../THIRD_PARTY_NOTICES.md)). See [font scale captures and runtime pixel measurements](evidence/editor-font-refresh/README.md) and [the visual-refresh captures](evidence/editor-visual-refresh/README.md).

All five UI-scale captures were made at 1× OS/framebuffer DPI on one native Wayland display. Different DPI values are applied from SDL framebuffer metrics, but monitor-to-monitor DPI switching and non-1× OS scale have not been visually verified. Live mouse interaction with Preferences was unavailable in the final capture session; the settings persistence/validation path is covered by the automated `editor_appearance` test.

```sh
bash tools/fetch-editor.sh
cmake --preset linux-gpu-release -DNK_EDITOR=ON -DNK_PHYSICS=ON -DNK_AUDIO=ON -DNK_STEAM_AUDIO=ON
cmake --build --preset linux-gpu-release
bash tools/run-editor.sh --tech-demo
```

If the host supplies a different SDL version, set `SDL3_DIR` to an exact 3.4.20 package as described in [Dependencies](DEPENDENCIES.md). Run `bash tools/run-editor.sh` for an empty scene or supply a scene file path. The launcher stores panel widths and the bottom panel height in `artifacts/editor/layout.txt`. Set `NK_EDITOR_FONT` to a local TrueType font path to override the default.

| Action | Control |
|---|---|
| Look and fly | Hold right mouse button, move the mouse and press W/A/S/D |
| Select | Click a rendered object or a hierarchy row |
| Focus the selection | F or **Focus** |
| Transform | Choose **Move**, **Rotate**, or **Scale**, then drag a colored axis. The rendered model updates during the drag; release commits one undo step. Use **Local** for entity-oriented axes. |
| Set grid and snapping | **View** menu. Translation uses the displayed step, rotation uses 15°, and scale uses a factor of 0.1. |
| Reparent | Drag a hierarchy row to another entity or **Scene Root** |
| Edit components | Select an entity, edit the Inspector, and choose **Apply Changes** |
| Edit scene lighting and mixing | Choose **Scene Root**, expand **Rendering** and **Lights**, edit the light fields, and choose **Apply Settings**. Light-only edits update Filament lights without reimporting scene models. |
| Place a model | Double-click a glTF/GLB file or drag it to the viewport |
| Open a scene | **File → Open Scene** (Ctrl+O), **File → Open Tech Demo**, or double-click a JSON file in the Asset Browser |
| Create a scene, save and save a copy | Ctrl+N, Ctrl+S and Ctrl+Shift+S |
| Undo and redo | Ctrl+Z and Ctrl+Y |
| Duplicate and delete | Ctrl+D and Delete |

Scene v1 stores visual material properties in glTF assets. Use the Inspector to change the model reference. Collider and light guides are projected overlays. Mesh guides sample large collider meshes, and scale gestures along world axes act on the nearest local scale components because the scene format uses TRS. The browser lists file sizes and types. The model importer reports mesh, material and texture counts in the Console. Asset-bearing scenes save beside their assets as described in [Scene editing](SCENE_EDITING.md).

Run `ctest --preset linux-gpu-release -R '^editor_native$' --output-on-failure` for the native presentation, resize, picking, transform, undo and repeated teardown check.

## Play and Stop

Select **Play** or press F5. Both use the same Play transition. Play starts from the selected scene camera, or the first perspective camera when a camera is unselected. The runtime takes over the editor window. Use W/A/S/D and mouse look, Space to jump, Shift to sprint, Ctrl to crouch, E to interact, G to drop, and F for the flashlight when the scene defines one. Click the **Stop** control in the play overlay or press Escape to return to the editor. Edits made before Play and their undo history are available when you return. Scene-open and Play-start failures appear in the editor status line and Console.

Play uses the scene's optional runtime modules. Build with physics, audio and Steam Audio for the v0.4.0 Tech Demo. Run `ctest --preset linux-gpu-release -R '^editor_play_isolation$|^industrial_demo_replay$' --output-on-failure` for repeated native Play/Stop and the full gameplay-route replay.
