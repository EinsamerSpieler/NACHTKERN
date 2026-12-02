# SPDX-License-Identifier: MPL-2.0
"""Capture NK-011 reference views and isolate each rendering control."""
import argparse
import copy
import json
from pathlib import Path
import shutil
import subprocess

from PIL import Image, ImageChops, ImageStat

CAMERA = "71000000-0000-4000-8000-000000000001"
FIXTURES = Path(__file__).resolve().parents[1] / "examples/pbr"
SIZE = (960, 540)
# Interior regions of the six spheres at the fixed 960 x 540 test camera.
CERAMIC = (220, 118, 306, 204)
CHROME = (437, 118, 523, 204)
RUST = (654, 118, 740, 204)
PAINT = (220, 336, 306, 422)
SIGNAL = (437, 336, 523, 422)


def write(path, data):
    path.write_text(json.dumps(data, indent=2) + "\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("nk", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--full-size", action="store_true")
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=False)
    fixture = args.output / "fixture"
    shutil.copytree(FIXTURES, fixture, ignore=shutil.ignore_patterns("__pycache__"))
    result = {}

    def cli(label, *command, expected=0, diagnostic=None):
        completed = subprocess.run([args.nk.resolve(), *command], capture_output=True,
                                   text=True, timeout=30)
        (args.output / f"{label}.log").write_text(completed.stdout + completed.stderr)
        if completed.returncode != expected or (diagnostic and diagnostic not in completed.stderr):
            raise RuntimeError(f"{label} failed, see its log")
        return completed.stdout

    def render(label, scene, size=SIZE):
        png = args.output / f"{label}.png"
        report = cli(label, "scene", "render", scene, "--camera", CAMERA,
                     "--width", str(size[0]), "--height", str(size[1]), "--output", png)
        payload = json.loads(report.splitlines()[-1])
        assert payload["gpu"]["backend"] == "Vulkan"
        with Image.open(png) as image:
            assert image.mode == "RGBA" and image.size == size
            assert image.getchannel("A").getextrema() == (255, 255)
            assert max(ImageStat.Stat(image.convert("RGB")).stddev) > 5
            return image.convert("RGB")

    def compare(label, baseline, variant, region, minimum):
        difference = ImageChops.difference(baseline, variant)
        if region:
            difference = difference.crop(region)
        delta = sum(ImageStat.Stat(difference).mean) / 3
        result[label] = {"mean_abs_rgb_delta": delta, "minimum": minimum}
        assert delta >= minimum, f"{label}: {delta:.4f} < {minimum}"

    baseline = render("materials", fixture / "materials.json")
    room = render("workshop", fixture / "workshop.json")
    cases = [
        ("base_color", "ceramic", CERAMIC, "pbrMetallicRoughness", "baseColorFactor", [0.7, 0.1, 0.06, 1]),
        ("metallic", "chrome", CHROME, "pbrMetallicRoughness", "metallicFactor", 0),
        ("roughness", "chrome", CHROME, "pbrMetallicRoughness", "roughnessFactor", 0.92),
        ("metallic_roughness_map", "painted", PAINT, "pbrMetallicRoughness", "metallicRoughnessTexture", None),
        ("albedo_map", "rust", RUST, "pbrMetallicRoughness", "baseColorTexture", None),
        ("normal_map", "rust", RUST, None, "normalTexture", None),
        ("occlusion_map", "rust", RUST, None, "occlusionTexture", None),
        ("emissive_map", "signal", SIGNAL, None, "emissiveTexture", None),
    ]
    for label, model, region, parent, key, value in cases:
        asset = fixture / "models" / f"{model}.gltf"
        original = asset.read_bytes()
        modified = json.loads(original)
        material = modified["materials"][0]
        target = material[parent] if parent else material
        if value is None:
            del target[key]
        else:
            target[key] = value
        write(asset, modified)
        try:
            compare(label, baseline, render(label, fixture / "materials.json"), region, 1.0)
        finally:
            asset.write_bytes(original)

    for label, scene, original, key, value, region, minimum in (
        ("ibl_diffuse", "materials", baseline, "environment_intensity", 0, CERAMIC, 2),
        ("ibl_reflection", "materials", baseline, "environment_intensity", 0, CHROME, 5),
        ("tone_mapping_hdr", "materials", baseline, "tone_mapping", "neutral", CHROME, 1),
        ("shadows", "workshop", room, "shadows", False, (240, 260, 730, 485), 0.5),
        ("ssao", "workshop", room, "ssao", False, (240, 230, 730, 480), 0.1),
    ):
        data = json.loads((fixture / f"{scene}.json").read_text())
        data["rendering"][key] = value
        target = fixture / f"{label}.json"
        write(target, data)
        compare(label, original, render(label, target), region, minimum)

    moved = json.loads((fixture / "workshop.json").read_text())
    moved["entities"][-1]["transform"]["position"][0] += 1.3
    write(fixture / "moved.json", moved)
    moved_image = render("moved", fixture / "moved.json")
    moved["rendering"]["shadows"] = False
    write(fixture / "moved_unshadowed.json", moved)
    # Compare shadow residuals from both poses, isolating geometry changes from lit differences.
    with Image.open(args.output / "shadows.png") as original_unshadowed:
        original_residual = ImageChops.difference(room, original_unshadowed.convert("RGB"))
    moved_residual = ImageChops.difference(moved_image, render("moved_unshadowed", fixture / "moved_unshadowed.json"))
    compare("moved_caster", original_residual, moved_residual, (300, 240, 680, 460), 0.25)

    source = fixture / "materials.json"
    target = fixture / "roundtrip.json"
    cli("scene-save", "scene", "save", source, target)
    original_settings = json.loads(source.read_text())["rendering"]
    saved_settings = json.loads(target.read_text())["rendering"]
    assert all(saved_settings[key] == value for key, value in original_settings.items())
    invalid = json.loads(source.read_text())
    invalid["rendering"]["tone_mapping"] = "invalid"
    write(target, invalid)
    cli("invalid-settings", "scene", "validate", target, expected=1, diagnostic="unknown tone mapping")
    invalid = json.loads(source.read_text())
    invalid["rendering"]["environment"] = "../studio_ibl.ktx"
    write(target, invalid)
    cli("invalid-path", "scene", "validate", target, expected=1, diagnostic="invalid environment path")
    invalid["rendering"]["environment"] = "truncated.ktx"
    write(target, invalid)
    (fixture / "truncated.ktx").write_bytes((fixture / "studio_ibl.ktx").read_bytes()[:-4])
    cli("truncated-ktx", "scene", "render", target, "--camera", CAMERA,
        "--output", args.output / "invalid.png", expected=1, diagnostic="invalid cmgen KTX1 environment")

    if args.full_size:
        for label in ("materials", "workshop"):
            for size in ((1920, 1080), (2560, 1440)):
                render(f"{label}-{size[0]}x{size[1]}", fixture / f"{label}.json", size)
    write(args.output / "image-checks.json", result)
    print(f"{len(result)} Vulkan image comparisons passed")


if __name__ == "__main__":
    main()
