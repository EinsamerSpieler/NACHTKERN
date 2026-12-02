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
    if motion == "dynamic":
        entities[-1]["interactable"] = {"kind":"generic", "prompt":f"Pick up {name}"}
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

# Divide the existing shop into three connected bays and add a service-lock gate.
body("Divider west", [-4.6, 1.5, 0], [0.18, 3, 7.8], material="concrete")
body("Divider east north", [4.6, 1.5, -2.5], [0.18, 3, 2.8], material="concrete")
body("Divider east south", [4.6, 1.5, 2.5], [0.18, 3, 2.8], material="concrete")
door_id = "15150000-0000-4000-8000-000000000001"
entities.append({"id": door_id, "name": "East inter-room sliding door",
    "transform": {"position": [4.6, 1.2, 0], "rotation": [0,0,0,1], "scale": [1,1,1]},
    "physics": {"motion": "kinematic", "shape": "box", "dimensions": [0.12,1.2,1.1]},
    "interactable": {"kind": "door", "prompt": "Open inter-room door", "travel": 0.8}})
entities.append({"id":"15150000-0000-4000-8000-000000000004","name":"Inter-room door visual",
    "parent":door_id,"asset":"models/steel.gltf","transform":
    {"position":[0,0,0],"rotation":[0,0,0,1],"scale":[0.24,2.4,2.2]}})
serial += 1
lever_id = f"14140000-0000-4000-8000-{serial:012x}"
entities.append({"id": lever_id, "name": "Service light lever", "transform":
    {"position": [3.8,1.1,0], "rotation": [0,0,0,1], "scale": [1,1,1]},
    "physics": {"motion":"static","shape":"box","dimensions":[0.18,0.42,0.16]},
    "interactable": {"kind":"switch","prompt":"Toggle service light","target":"15150000-0000-4000-8000-000000000003"}})
entities.append({"id":"15150000-0000-4000-8000-000000000005","name":"Service lever visual",
    "parent":lever_id,"asset":"models/amber.gltf","transform":
    {"position":[0,0,0],"rotation":[0,0,0,1],"scale":[0.3,0.7,0.3]}})
lamp_control = "15150000-0000-4000-8000-000000000003"
entities.append({"id":lamp_control,"name":"Amber service lamp control","transform":
    {"position":[-3.75,1.2,-0.6],"rotation":[0,0,0,1],"scale":[1,1,1]},
    "physics":{"motion":"static","shape":"box","dimensions":[0.22,0.3,0.18]},
    "interactable":{"kind":"generic","prompt":"Service lamp: on","enabled":True}})
entities.append({"id":"15150000-0000-4000-8000-000000000006","name":"Service lamp control visual",
    "parent":lamp_control,"asset":"models/beacon.gltf","transform":
    {"position":[0,0,0],"rotation":[0,0,0,1],"scale":[0.3,0.3,0.3]}})
for light in scene["rendering"]["lights"]:
    if light["name"] == "Amber service lamp": light["control_entity"] = lamp_control
trigger_id = "15150000-0000-4000-8000-000000000002"
entities.append({"id":trigger_id,"name":"Workshop entry trigger","transform":
    {"position":[0,0.5,4.2],"rotation":[0,0,0,1],"scale":[1,1,1]},
    "physics":{"motion":"static","shape":"box","dimensions":[3,0.5,0.25]},
    "trigger":{"events":["entered_workshop","left_workshop"]}})
(root / "workshop-physics.json").write_text(json.dumps(scene, indent=2) + "\n")
