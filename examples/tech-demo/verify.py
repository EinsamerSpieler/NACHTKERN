#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Verify the route and gate collision through actual fixed-tick engine inputs."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile

binary, scene, evidence = map(Path, sys.argv[1:4])
if sys.argv[4:] == ["--generate"]:
    subprocess.run([sys.executable, Path(__file__).with_name("generate.py"), scene.parent],
                   check=True, timeout=30)
elif sys.argv[4:]:
    raise SystemExit("Expected optional --generate")
route = Path(__file__).with_name("route.txt")
camera = json.loads(scene.with_name("cameras.json").read_text())["start"]
ids = {e["name"]: e["id"] for e in json.loads(scene.read_text())["entities"]}
evidence.mkdir(parents=True, exist_ok=True)


def run(inputs, label):
    result = subprocess.run([binary, scene, camera, inputs], text=True, capture_output=True, timeout=30)
    (evidence / f"{label}.trace").write_text(result.stdout)
    (evidence / f"{label}.timing").write_text(result.stderr)
    result.check_returncode()
    return [line.split() for line in result.stdout.splitlines()]


def require(condition, label):
    if not condition:
        raise RuntimeError(label)


first = run(route, "route-1")
second = run(route, "route-2")
require(first == second, "The same inputs produced different event, position or PCM-energy traces")
used = [(row[2], row[3], row[4]) for row in first if row[0] == "use"]
gate = ids["Service wing lift gate"]
require(used == [(gate, "1", "0"), (ids["Gate interlock cabinet"], "0", "1"), (gate, "0", "1"),
                 (ids["Machine light cabinet"], "0", "1"),
                 (ids["Carryable equipment case"], "0", "1")], "Unexpected interaction sequence")
states = {row[1]: row[2:] for row in first if row[0] == "state"}
require(states[gate][0] == "0" and float(states[gate][2]) > 3.5, "Gate did not reach open position")
require(states[ids["Work light relay"]][1] == "1", "Machine work light relay did not switch on")
events = [row for row in first if row[0] == "event"]
for name in ("entry", "machine", "storage", "exit"):
    require(any(row[-1] == f"enter_{name}" for row in events), f"Missing {name} trigger")
case = ids["Carryable equipment case"]
require(any(row[2:4] == [case, "7"] for row in events) and any(row[2:4] == [case, "8"] for row in events),
        "Case pickup or drop event missing")
sounds = [row[2] for row in first if row[0] == "sound"]
for key in ("footstep", "switch", "door", "impact.metal"):
    require(any(sound.startswith(key) for sound in sounds), f"No mixed {key} event")
with tempfile.TemporaryDirectory() as temp:
    probe = Path(temp) / "locked.txt"
    probe.write_text("push 260 1 0 0 0 -\n")
    rows = run(probe, "locked-collision")
    end = next(row for row in rows if row[:2] == ["position", "push"])
    require(-9.8 < float(end[5]) < -9.3 and abs(float(end[4])) < .02, "Locked gate did not stop movement")
print("Route matched twice. Locked gate blocked movement; exit and all room triggers passed.")
