#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Generate the headless physics fixture and optional independent benchmark bodies."""
import argparse
import json
import math
from pathlib import Path

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("output", type=Path)
parser.add_argument("--bodies", type=int)
args = parser.parse_args()
if args.bodies is not None and not 1 <= args.bodies <= 4096:
    parser.error("body count must be between 1 and 4096")
entities = []


def add(name, position, dimensions, motion="static", shape="box", angle=0, **extra):
    entities.append({
        "id": f"13130000-0000-4000-8000-{len(entities)+1:012x}", "name": name,
        "transform": {"position": position, "rotation": [0, 0, math.sin(angle/2), math.cos(angle/2)],
                      "scale": [1, 1, 1]},
        "physics": {"motion": motion, "shape": shape, "dimensions": dimensions, **extra},
    })


if args.bodies is None:
    add("Ground", [0, -0.5, 0], [12, 0.5, 12])
    add("Ramp", [-5, 1, 0], [3, 0.15, 2], angle=0.35)
    add("Ball above ramp", [-4, 5, 0], [0.4, 0.4, 0.4], "dynamic", "sphere")
    add("Falling capsule", [4, 5, 0], [0.3, 0.6, 0.3], "dynamic", "capsule")
    for level in range(5):
        add(f"Stack {level}", [0, 0.51 + level * 1.01, 0], [0.5]*3, "dynamic")
    for body in entities.copy():
        half = body["physics"]["dimensions"]
        entities.append({
            "id": f"13130000-0000-4000-8000-{len(entities)+1:012x}", "name": body["name"] + " marker",
            "asset": "models/block.gltf", "parent": body["id"],
            "transform": {"position": [0, 0, 0], "rotation": [0, 0, 0, 1],
                          "scale": [2*x for x in half]},
        })
    entities.append({
        "id": "13130000-0000-4000-8000-0000000000ff", "name": "Physics overlook",
        "transform": {"position": [0, 4, 16], "rotation": [-0.0871557427, 0, 0, 0.9961946981], "scale": [1, 1, 1]},
        "camera": {"projection": "perspective", "fov_degrees": 65, "ortho_height": 8, "near": 0.05, "far": 100},
    })
else:
    width = math.ceil(math.sqrt(args.bodies))
    add("Ground", [width, -0.5, width], [width+1, 0.5, width+1])
    for index in range(args.bodies):
        add(f"Ball {index}", [2*(index % width), 2 + index % 7 * 0.3, 2*(index // width)],
            [0.4]*3, "dynamic", "sphere", sleep=False)
args.output.write_text(json.dumps({"schema_version": 1, "gravity": [0, -9.81, 0],
                                   "entities": entities}, indent=2) + "\n")
