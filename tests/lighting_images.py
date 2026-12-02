# SPDX-License-Identifier: MPL-2.0
"""NK-012 Vulkan image, settings, and native input checks."""
import argparse
import copy
import json
from pathlib import Path
import shutil
import subprocess

from PIL import Image, ImageChops, ImageStat

CAMERA = "71000000-0000-4000-8000-000000000001"
PLAYER = "71000000-0000-4000-8000-0000000000ff"
ROOT = Path(__file__).resolve().parents[1]
SIZE = (960, 540)


def write(path, data):
    path.write_text(json.dumps(data, indent=2) + "\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("nk", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--full-size", action="store_true")
    parser.add_argument("--wayland", action="store_true")
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=False)
    fixture = args.output / "fixture"
    shutil.copytree(ROOT / "examples/pbr", fixture)
    source = fixture / "workshop-lighting.json"
    room = json.loads(source.read_text())
    report = {}

    def cli(label, *command, expected=0, diagnostic=None):
        completed = subprocess.run([args.nk.resolve(), *command], capture_output=True,
                                   text=True, timeout=30)
        (args.output / f"{label}.log").write_text(completed.stdout + completed.stderr)
        assert completed.returncode == expected, f"{label}: exit {completed.returncode}"
        if diagnostic:
            assert diagnostic in completed.stderr, label
        if completed.stdout.startswith("{"):
            return json.loads(completed.stdout)

    def render(label, scene, *options, size=SIZE, camera=CAMERA):
        path = args.output / f"{label}.png"
        result = cli(label, "scene", "render", scene, "--camera", camera,
                     "--width", str(size[0]), "--height", str(size[1]), "--output", path, *options)
        assert result["gpu"]["backend"] == "Vulkan"
        with Image.open(path) as image:
            assert image.mode == "RGBA" and image.size == size
            assert image.getchannel("A").getextrema() == (255, 255)
            rgb = image.convert("RGB")
            assert max(ImageStat.Stat(rgb).stddev) > 5
            return rgb, result["rendering"]

    def compare(label, left, right, threshold, region=None):
        difference = ImageChops.difference(left, right)
        if region:
            difference = difference.crop(region)
        delta = sum(ImageStat.Stat(difference).mean) / 3
        report[label] = {"mean_abs_rgb_delta": delta, "minimum": threshold}
        write(args.output / "image-checks.json", report)
        assert delta >= threshold, f"{label}: {delta:.5f} < {threshold}"

    def variant(name, modify):
        data = copy.deepcopy(room)
        modify(data)
        path = fixture / f"{name}.json"
        write(path, data)
        return path

    baseline, settings = render("workshop", source)
    assert [light["type"] for light in settings["lights"]] == ["directional", "point", "spot", "spot"]
    assert [light["unit"] for light in settings["lights"]] == ["lux", "lm", "lm", "lm"]
    assert settings["preset"] == "high" and settings["ssao"] and settings["bloom_strength"] > 0
    assert settings["exposure"]["iso"] == 200 and not settings["flashlight_enabled"]
    assert settings["lights"][-1]["intensity"] == 0
    diagnostic = cli("lighting-diagnostics", "scene", "lighting", source)
    assert diagnostic["rendering"]["lights"][:-1] == settings["lights"][:-1]

    for i, kind in enumerate(("directional", "point", "spot")):
        path = variant(f"no-{kind}", lambda d: d["rendering"]["lights"][i].update(intensity=0))
        compare(f"{kind}_illumination", baseline, render(f"no-{kind}", path)[0], 0.5)
    for i, kind in ((1, "point"), (2, "spot")):
        path = variant(f"no-{kind}-shadow", lambda d: d["rendering"]["lights"][i].update(shadows=False))
        compare(f"{kind}_shadow", baseline, render(f"no-{kind}-shadow", path)[0], 0.05)
    for label, key, value, threshold in (
        ("bloom", "bloom_strength", 0, 0.05),
        ("ambient_occlusion", "ssao", False, 0.06),
        ("anti_aliasing", "aa", "none", 0.025),
    ):
        path = variant(f"no-{label}", lambda d: d["rendering"].update({key: value}))
        compare(label, baseline, render(f"no-{label}", path)[0], threshold)
    path = variant("low-iso", lambda d: d["entities"][0]["camera"]["exposure"].update(iso=50))
    dimmer, exposure = render("low-iso", path)
    compare("exposure", baseline, dimmer, 4)
    assert exposure["exposure"]["iso"] == 50
    assert ImageStat.Stat(baseline.crop((200, 150, 730, 455))).mean[0] > ImageStat.Stat(
        dimmer.crop((200, 150, 730, 455))).mean[0]

    pulse, pulse_settings = render("pulse-minimum", source, "--light-time", "1")
    compare("live_light_intensity", baseline, pulse, 0.3)
    assert pulse_settings["lights"][1]["intensity"] == settings["lights"][1]["intensity"] / 4
    first_person, _ = render("player-off", source, camera=PLAYER)
    flashlight, on = render("player-on", source, "--flashlight", "on", camera=PLAYER)
    compare("flashlight", first_person, flashlight, 1)
    assert on["flashlight_enabled"] and on["lights"][-1]["shadow_caster"]
    assert abs(on["lights"][-1]["position"][1] - 1.65) < 0.001

    material = fixture / "materials.json"
    lit, _ = render("material-lit", material)
    unlit, debug = render("material-base-color", material, "--debug-view", "base-color")
    compare("base_color_debug", lit, unlit, 5, (440, 130, 520, 195))
    assert debug["debug_view"] == "base-color"
    direct, debug = render("material-direct", material, "--debug-view", "direct")
    compare("direct_lighting_debug", lit, direct, 5, (440, 130, 520, 195))
    assert debug["environment_intensity"] == 0
    # The reference room includes both external glTF and GLB material models.
    shutil.copytree(ROOT / "examples/reference", args.output / "reference")
    render("glb-base-color", args.output / "reference/scene.json", "--debug-view", "base-color",
           camera="60000000-0000-4000-8000-000000000011")

    for preset, aa, shadow_size, ssao in (
        ("low", "none", 512, False), ("medium", "fxaa", 1024, True),
        ("high", "fxaa", 2048, True), ("ultra", "msaa4", 2048, True),
    ):
        path = variant(preset, lambda d: d.update(rendering={"preset": preset}))
        _, effective = render(f"preset-{preset}", path)
        assert (effective["aa"], effective["shadow_size"], effective["ssao"]) == (aa, shadow_size, ssao)

    path = fixture / "saved.json"
    second = fixture / "saved-twice.json"
    cli("save", "scene", "save", source, path)
    cli("save-twice", "scene", "save", path, second)
    assert path.read_bytes() == second.read_bytes()
    saved = json.loads(path.read_text())
    assert saved["entities"][0]["camera"]["exposure"] == room["entities"][0]["camera"]["exposure"]
    for key in ("lights", "flashlight"):
        assert saved["rendering"][key]
    bad = variant("bad-lights", lambda d: d["rendering"]["lights"].extend(
        [copy.deepcopy(d["rendering"]["lights"][1])]))
    cli("invalid-shadows", "scene", "validate", bad, expected=1, diagnostic="shadow face budget")
    bad = variant("bad-exposure", lambda d: d["entities"][0]["camera"]["exposure"].update(iso=-1))
    cli("invalid-exposure", "scene", "validate", bad, expected=1, diagnostic="out of range: iso")

    if args.wayland:
        play = cli("wayland", "scene", "play", source, "--camera", PLAYER, "--smoke")
        assert play["input_probe"] and play["flashlight_probe"] and play["rendering"]["flashlight_enabled"]
        assert play["presented_frames"] >= 2
    if args.full_size:
        for size in ((1920, 1080), (2560, 1440)):
            suffix = f"{size[0]}x{size[1]}"
            render(f"workshop-{suffix}", source, size=size)
            render(f"flashlight-{suffix}", source, "--flashlight", "on", camera=PLAYER, size=size)
    print(f"{len(report)} Vulkan lighting comparisons passed")


if __name__ == "__main__":
    main()
