#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Create a self-contained sound-enabled copy of the physics workshop."""
import json
from pathlib import Path
import shutil
import subprocess
import sys

out = Path(sys.argv[1]).resolve()
source = Path(__file__).resolve().parents[1] / "pbr"
subprocess.run([sys.executable, Path(__file__).with_name("generate.py"), out], check=True)
shutil.copytree(source / "models", out / "models", dirs_exist_ok=True)
shutil.copyfile(source / "studio_ibl.ktx", out / "studio_ibl.ktx")

workshop = json.loads((source / "workshop-physics.json").read_text())
fixture = json.loads((out / "scene.json").read_text())
materials = {
    "steel": {"absorption": [0.06, 0.1, 0.17], "transmission": [0.18, 0.056, 0.013]},
    "concrete": {"absorption": [0.12, 0.22, 0.33], "transmission": [0.1, 0.028, 0.007]},
}
for entity in workshop["entities"]:
    if entity.get("physics") and not entity.get("trigger"):
        lower_name = entity["name"].lower()
        material = "steel" if any(word in lower_name for word in ("door", "step", "rail", "crate")) else "concrete"
        entity["acoustic_material"] = materials[material]
        entity["acoustic_material"]["surface"] = "metal" if material == "steel" else "concrete"
    if entity["id"] == "71000000-0000-4000-8000-0000000000ff":
        entity["audio_listener"] = {}
for entity, name, position in zip(fixture["entities"], ("Service signal", "Ventilation"), ([5.5, 1.4, 0], [-4.3, 1.5, -2])):
    entity["name"] = name
    entity["transform"]["position"] = position
    entity["audio_source"]["directivity"] = 0.25
    entity["audio_source"]["asset"] = "test-tone.wav" if name == "Service signal" else "ventilation.wav"
    entity["audio_source"]["bus"] = "sfx" if name == "Service signal" else "ambience"
    workshop["entities"].append(entity)
machine = json.loads(json.dumps(fixture["entities"][1]))
machine["id"] = "84000000-0000-4000-8000-000000000004"
machine["name"] = "Industrial machine hum"
machine["transform"]["position"] = [5.2, 1.1, -1.5]
machine["audio_source"].update(asset="machine-hum.wav", bus="ambience", volume=0.65, directivity=0.1)
workshop["entities"].append(machine)

events = []
for surface in ("concrete", "metal", "wood", "gravel"):
    for gait, gain in (("walk", 1.0), ("sprint", 1.15), ("crouch", 0.62)):
        events.append({"name": f"footstep.{surface}.{gait}", "bus": "sfx", "volume": gain,
            "variants": [{"asset": f"step-{surface}-{variant}.wav", "volume": 1.0 - 0.06 * variant,
                          "pitch": 0.96 + 0.04 * variant} for variant in range(3)]})
    events.append({"name": f"land.{surface}", "bus": "sfx", "volume": 1.25,
        "variants": [{"asset": f"impact-{surface}-{variant}.wav", "volume": 1.2, "pitch": 0.78 + 0.06 * variant}
                     for variant in range(3)]})
for surface in ("concrete", "metal", "wood", "gravel"):
    events.append({"name": f"impact.{surface}", "bus": "sfx", "volume": 0.8,
        "variants": [{"asset": f"impact-{surface}-{variant}.wav", "volume": 0.9,
                      "pitch": 0.9 + variant * 0.08} for variant in range(3)]})
for name, surface in (("door", "metal"), ("switch", "metal"), ("impact", "concrete")):
    events.append({"name": name, "bus": "sfx", "volume": 0.8 if name == "door" else 0.7,
        "variants": [{"asset": f"step-{surface}-{variant}.wav", "volume": 0.9, "pitch": 0.8 + variant * 0.1}
                     for variant in range(3)]})

workshop["audio"] = {"quality": "room", "max_voices": 16, "gains": [0.6, 1, 1, 0.65, 1, 1],
    "event_seed": 241118, "zone_fade_seconds": 0.7, "events": events,
    "zones": [
        {"name": "ventilation-bay", "center": [-4.3, 0, -2], "half_extents": [3, 2, 4],
         "bus": "ambience", "gain": 0.9, "fade_distance": 2.5},
        {"name": "machine-bay", "center": [5.2, 0, -1.5], "half_extents": [3, 2, 3],
         "bus": "ambience", "gain": 0.72, "fade_distance": 3.0}
    ]}
(out / "workshop-audio.json").write_text(json.dumps(workshop, indent=2) + "\n")
