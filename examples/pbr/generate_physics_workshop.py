#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Derive the physics workshop from the original lighting fixture."""
import json
import math
from pathlib import Path

root = Path(__file__).resolve().parent
scene = json.loads((root / "workshop-lighting.json").read_text())
entities = scene["entities"]
serial = 0


def body(name, position, size, angle=0, motion="static", material=None):
    global serial
    serial += 1
    identifier = f"14140000-0000-4000-8000-{serial:012x}"
    transform = {"position": position, "rotation": [math.sin(angle/2), 0, 0, math.cos(angle/2)],
                 "scale": [1, 1, 1]}
    entities.append({"id": identifier, "name": name, "transform": transform,
                     "physics": {"motion": motion, "shape": "box", "dimensions": [x/2 for x in size],
                                 "friction": 0.6, "continuous": motion == "dynamic"}})
    if material:
        serial += 1
        entities.append({"id": f"14140000-0000-4000-8000-{serial:012x}", "name": name + " model",
                         "asset": f"models/{material}.gltf", "parent": identifier,
                         "transform": {"position": [0, 0, 0], "rotation": [0, 0, 0, 1], "scale": size}})


for entity in entities.copy():
    if entity.get("asset") and entity["name"] not in {"Safety stripe", "Emissive service marker"}:
        transform = entity["transform"]
        body(entity["name"] + " collision", transform["position"], transform["scale"])

for step in range(3):
    height = 0.18 * (step + 1)
    body(f"Workshop step {step+1}", [-4.3, height/2, 1.6-step*0.42],
         [1.35, height, 0.42], material="steel")
body("Training ramp", [4.6, 0.35, -1.05], [1.1, 0.14, 2.4], 0.28, material="steel")
body("Low clearance gate", [2, 1.35, 3.5], [1.6, 0.28, 1.2], material="steel")
body("Push crate A", [-1.3, 0.28, 2.6], [0.55]*3, motion="dynamic", material="amber")
body("Push crate B", [-1.3, 0.85, 2.6], [0.55]*3, motion="dynamic", material="steel")
body("Front safety toe board", [0, 0.16, 5.85], [13, 0.32, 0.2], material="amber")
(root / "workshop-physics.json").write_text(json.dumps(scene, indent=2) + "\n")
