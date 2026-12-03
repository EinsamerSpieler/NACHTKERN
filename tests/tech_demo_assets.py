#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Check the industrial demo's PBR maps, dimensions and glTF sampler contract."""
import importlib.util
import json
import math
from pathlib import Path
import sys

root = Path(sys.argv[1])
modules = root / "modules"
spec = importlib.util.spec_from_file_location(
    "tech_demo_modules", Path(__file__).resolve().parents[1] / "examples/tech-demo/modules.py")
module_generator = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module_generator)


def dimensions(path):
    data = path.read_bytes()
    if data[:2] != b"\xff\xd8":
        raise AssertionError(f"not a JPEG: {path}")
    offset = 2
    while offset < len(data):
        if data[offset] != 0xff:
            offset += 1
            continue
        while data[offset] == 0xff:
            offset += 1
        marker = data[offset]
        offset += 1
        if marker in (0xd8, 0xd9, 0x01) or 0xd0 <= marker <= 0xd7:
            continue
        length = int.from_bytes(data[offset:offset + 2], "big")
        if marker in (0xc0, 0xc1, 0xc2, 0xc3, 0xc5, 0xc6, 0xc7,
                      0xc9, 0xca, 0xcb, 0xcd, 0xce, 0xcf):
            height = int.from_bytes(data[offset + 3:offset + 5], "big")
            width = int.from_bytes(data[offset + 5:offset + 7], "big")
            return width, height
        offset += length
    raise AssertionError(f"JPEG has no supported frame header: {path}")


expected = {
    "concrete": "concrete",
    "floor": "floor",
    "steel": "steel",
    "rust": "rust",
}
resolutions = {2048: 0, 1024: 0}

used = set()
for path in modules.glob("*.gltf"):
    model = json.loads(path.read_text())
    assert model["samplers"] == [{"magFilter": 9729, "minFilter": 9987,
                                   "wrapS": 10497, "wrapT": 10497}], path
    assert all(texture.get("sampler") == 0 for texture in model["textures"]), path
    texture_images = [model["images"][texture["source"]]["uri"] for texture in model["textures"]]
    pbr_resolution = None
    for material in model["materials"]:
        name = material["name"]
        if name not in expected:
            continue
        stem = expected[name]
        base_color = material["pbrMetallicRoughness"]["baseColorTexture"]["index"]
        metallic_roughness = material["pbrMetallicRoughness"]["metallicRoughnessTexture"]["index"]
        base_path = modules / texture_images[base_color]
        width, height = dimensions(base_path)
        assert width == height and width in resolutions, f"unexpected PBR dimensions: {base_path}"
        pbr_resolution = width if pbr_resolution is None else pbr_resolution
        assert width == pbr_resolution, f"mixed texture resolutions within module: {path}"
        assert metallic_roughness == material["occlusionTexture"]["index"]
        assert texture_images[metallic_roughness] == f"{stem}_arm{'_1k' if width == 1024 else ''}.jpg"
        assert texture_images[material["normalTexture"]["index"]] == f"{stem}_normal{'_1k' if width == 1024 else ''}.jpg"
        assert texture_images[base_color] == f"{stem}_base{'_1k' if width == 1024 else ''}.jpg"
        used.add(name)
    if pbr_resolution is not None:
        resolutions[pbr_resolution] += 1

assert used == set(expected), f"missing PBR materials: {set(expected) - used}"

# Verify authored world-space dimensions control tiling on planes and curved parts.
plane = module_generator.Module()
plane.quad("concrete", [(0, 0, 0), (4, 0, 0), (4, 0, 8), (0, 0, 8)], (0, 1, 0), 4, 8)
plane_uv = [v[2] for v in plane.vertices["concrete"]]
assert max(uv[0] for uv in plane_uv) == 1.0
assert max(uv[1] for uv in plane_uv) == 2.0
pipe = module_generator.Module().pipe("steel", (0, 0, 0), .5, 2, sides=32)
pipe_uv = [v[2] for v in pipe.vertices["steel"]]
assert math.isclose(max(uv[0] for uv in pipe_uv), math.pi * .5, rel_tol=1e-6)
assert max(uv[1] for uv in pipe_uv) == 1.0
assert all((modules / f"{stem}_{channel}{suffix}.jpg").is_file()
           for stem in expected.values() for channel in ("base", "normal", "arm")
           for suffix in ("", "_1k"))
print(f"Validated 24 PBR maps (2K and derived 1K), material channels, and trilinear repeat samplers across {len(list(modules.glob('*.gltf')))} glTF modules; {resolutions[2048]} modules at 2K, {resolutions[1024]} at 1K.")
