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
        material = "steel" if "door" in entity["name"].lower() else "concrete"
        entity["acoustic_material"] = materials[material]
    if entity["id"] == "71000000-0000-4000-8000-0000000000ff":
        entity["audio_listener"] = {}
for entity, name, position in zip(fixture["entities"], ("Service signal", "Ventilation"), ([5.5, 1.4, 0], [-4.3, 1.5, -2])):
    entity["name"] = name
    entity["transform"]["position"] = position
    entity["audio_source"]["directivity"] = 0.25
    workshop["entities"].append(entity)
workshop["audio"] = {"quality": "room", "max_voices": 8, "gains": [0.6, 1, 1, 0.6, 1, 1]}
(out / "workshop-audio.json").write_text(json.dumps(workshop, indent=2) + "\n")
