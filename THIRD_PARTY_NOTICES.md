# Third-party notices

NACHTKERN fetches some dependencies at build time; it does not vendor them into the source tree. The following inventory was checked against the pinned dependency manifest, CMake link inputs, fetched source notices, and the Filament v1.81.0 `matc --license` output on 2026-12-01. The copied upstream notices are in [`LICENSES/third-party`](LICENSES/third-party/).

| Dependency used by the current Linux build | Pinned version / origin | License | Notice |
|---|---|---|---|
| Filament SDK and gltfio | v1.81.0 official Linux x86-64 SDK | Apache-2.0; SDK has bundled third-party notices | `filament-Apache-2.0.txt`, selected upstream third-party notices, `filament-matc-notices.txt` |
| EnTT | 3.15.0, fetched by checksum | MIT | `entt-MIT.txt` |
| nlohmann/json | 3.12.0, fetched by checksum | MIT | `nlohmann-json-MIT.txt` |
| miniaudio (optional, `NK_AUDIO=ON`) | 0.11.23, archive and header verified by SHA-256 | MIT-0 option | `miniaudio.txt` |
| Steam Audio (optional, `NK_STEAM_AUDIO=ON`) | Native C SDK 4.8.1, official Linux x86-64 binary | Apache-2.0 | `SteamAudio-Apache-2.0.txt` |
| Jolt Physics (optional, `NK_PHYSICS=ON`) | 5.4.0, source pinned by commit and SHA-256 | MIT | `JoltPhysics.txt` |
| cgltf, stb, meshoptimizer, Draco, Basis Universal, Abseil, Dawn, smol-v, zstd | Provided/used through Filament SDK or matching source headers | Upstream project-specific terms; see each copied notice | matching `filament-*.txt` |
| SDL3 | 3.4.20 host package | Zlib | `SDL3-Zlib.txt` |
| Inter Regular | v4.1, bundled for editor UI | SIL Open Font License 1.1 | `Inter-OFL-1.1.txt` |
| libpng | 1.6.59 host package | PNG Reference Library License version 2 | `libpng-license.txt` |
| X11 link dependency | 1.8.14 host package | X11 license | `X11-license.txt` |
| libc++ / libc++abi | 23.1.5 host packages, build toolchain | Apache-2.0 WITH LLVM-exception | LLVM's upstream license applies; not redistributed by this source repository |
| Vulkan Validation Layers | 1.4.363.1, test-only host package | Apache-2.0 | Not part of runtime; test dependency only |

The Filament `matc --license` output covers licenses reported by that tool; it is not represented as a complete SBOM for every object in the prebuilt SDK. The lock file's `notice_sources` records Filament's upstream notice locations. Before distributing compiled binaries or repackaging the SDK, re-check the exact SDK's bundled notices and each dynamically linked system library for that target. No third-party binaries or fetched dependency trees are committed here.

Dear ImGui 1.92.5 is also used by the optional native editor (MIT); see the pinned Filament archive and [Dear ImGui MIT license](LICENSES/third-party/dear-imgui-MIT.txt). The editor's custom monochrome toolbar drawings follow Feather icon motifs; the adapted icon artwork is covered by the [Feather MIT license](LICENSES/third-party/Feather-Icons-MIT.txt). Jolt is an optional current build input when `NK_PHYSICS=ON`. Current reference geometry, textures, and scene data are generated in-repository; see [`examples/reference/PROVENANCE.md`](examples/reference/PROVENANCE.md).

Jolt Physics v5.4.0 is an optional dependency distributed under the MIT license. See [the upstream notice](LICENSES/JoltPhysics.txt) and [the pinned source](docs/dependencies.lock.json).

The optional native editor builds Dear ImGui 1.92.5 (MIT) from the pinned Filament archive. The filagui helper and UI blit material use Apache-2.0 under the existing Filament license. Inter Regular v4.1 is bundled for predictable editor typography; its SIL Open Font License 1.1 is included in `LICENSES/third-party/Inter-OFL-1.1.txt`.

[Dear ImGui MIT license](LICENSES/third-party/dear-imgui-MIT.txt)
