# ADR-003 Scene rendering and material assets

## Decision

Scene v1 accepts optional `rendering` settings for a relative environment path, environment and directional light intensity, shadow casting, SSAO, and ACES or PBR Neutral tone mapping. An omitted block preserves the previous scene and DESCENT rendering path. Save and edit preserve the settings.

Use glTF 2.0 metallic-roughness materials as the serialized material format. Filament gltfio interprets base color and emissive textures as sRGB, normal and occlusion textures as linear, and metallic/roughness as the B/G channels of the linear packed texture. Use standard glTF factors and textures. There is no separate scene material override system.

Use the SDK cmgen tool to convert a linear HDR environment into a prefiltered cubemap and nine diffuse irradiance coefficients. The renderer accepts the little-endian cmgen KTX1 packed RGB float cubemap profile, with bounded dimensions, metadata and mip payloads. KTX lifetimes remain with Filament until its upload callback. Filament performs indirect lighting, specular reflections, direct shadow mapping, SSAO, and color grading of the HDR scene. The framebuffer readback remains SDR RGBA8 sRGB.

## Alternatives and consequences

Custom shaders, material JSON and a general-purpose environment importer would duplicate existing Filament functionality. The selected profile requires offline environment preparation, and one environment is shared across the scene. The directional light retains its fixed direction and color. Reflection probes, screen-space reflections, automated exposure, HDR display output and light authoring controls are outside this work package. Geometry changes produce new shadow maps. There is no animation authoring in this package.

## Acceptance

Run the NK-011 image checks in `examples/pbr/README.md`. The two example scenes exercise glTF material maps, direct and indirect lighting, and color grading on Vulkan. The checks vary each input individually, verify the shadow difference between two caster positions, and cover scene save and invalid environment data.
