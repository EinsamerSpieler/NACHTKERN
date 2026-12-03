#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Verify deterministic gameplay audio events in real engine-generated stereo WAV output."""
import array
import json
import math
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

binary, workshop_generator, replay_csv, movement_test = map(Path, sys.argv[1:5])
physics_enabled = sys.argv[5] == "1"

def require(ok, message):
    if not ok:
        raise AssertionError(message)

with tempfile.TemporaryDirectory(prefix="nk-audio-events-") as temporary:
    root = Path(temporary)
    subprocess.run([sys.executable, workshop_generator, root / "fixture"], check=True)
    scene_path = root / "fixture" / "workshop-audio.json"
    scene = json.loads(scene_path.read_text())
    audio = scene["audio"]
    require(len(audio["events"]) >= 15, "event catalog is incomplete")
    require({z["name"] for z in audio["zones"]} == {"ventilation-bay", "machine-bay"}, "ambient zones missing")
    require({e["acoustic_material"]["surface"] for e in scene["entities"] if "acoustic_material" in e} >= {"concrete", "metal"},
            "surface assignments missing")
    movement_wav = root / "jolt-footsteps.wav"
    movement = subprocess.run([movement_test, scene_path, movement_wav], capture_output=True, text=True)
    require(movement.returncode == 0, f"movement-driven step test failed: {movement.stderr} {movement.stdout}")
    require(movement_wav.exists() and movement_wav.stat().st_size > 44, "Jolt movement replay did not write captured mixer PCM")
    movement_trace = Path(str(movement_wav) + ".events.csv")
    require(movement_trace.exists(), "Jolt physical-state event trace missing")
    movement_events = movement_trace.read_text().splitlines()
    require(any(",footstep.concrete.walk,concrete," in line for line in movement_events), "grounded walk event absent")
    require(any(",footstep.concrete.sprint,concrete," in line for line in movement_events), "grounded sprint event absent")
    require(any(",footstep.concrete.crouch,concrete," in line for line in movement_events), "grounded crouch event absent")
    require(any(",footstep.metal.walk,metal," in line for line in movement_events), "stair surface event absent")
    require(sum(",land.concrete,concrete," in line for line in movement_events) == 8,
        "single jump, high fall, and repeated walk/sprint jumps must each produce one material-specific landing")
    land_rows = [line.split(",") for line in movement_events[1:] if ",land." in line]
    require(len(land_rows) == 8 and all(row[3].startswith("impact-") for row in land_rows),
        "landing cues must use distinct impact samples instead of footstep recordings")
    movement_raw = movement_wav.read_bytes()
    require(movement_raw[:4] == b"RIFF" and movement_raw[8:12] == b"WAVE", "Jolt audio proof is not WAV")
    movement_data = next((movement_raw[o+8:o+8+struct.unpack_from("<I", movement_raw, o+4)[0]]
        for o in range(12, len(movement_raw)-8) if movement_raw[o:o+4] == b"data"), b"")
    require(len(movement_data) > 1024 and len(movement_data) % 8 == 0, "captured stereo mixer PCM is empty or malformed")
    movement_pcm = array.array("f", movement_data)
    if sys.byteorder == "big": movement_pcm.byteswap()
    require(all(math.isfinite(x) and abs(x) <= 1 for x in movement_pcm), "invalid Jolt mixer samples or clipping")
    require(max(map(abs, movement_pcm)) > 0.02 and sum(x*x for x in movement_pcm)/len(movement_pcm) > 1e-7,
        "Jolt footsteps and landings produced no audible mixer signal")
    malformed = json.loads(json.dumps(scene))
    malformed["audio"]["events"][0]["variants"][0]["asset"] = "../outside.wav"
    malformed_path = root / "invalid-event-scene.json"
    malformed_path.write_text(json.dumps(malformed))
    invalid = subprocess.run([binary, "replay", malformed_path, replay_csv, root / "rejected.wav", "4"],
                             capture_output=True, text=True)
    require(invalid.returncode != 0, "unsafe audio event asset path accepted")
    outputs = [root / "run-a.wav", root / "run-b.wav"]
    for output in outputs:
        result = subprocess.run([binary, "replay", scene_path, replay_csv, output, "4"], capture_output=True, text=True)
        require(result.returncode == 0, f"event replay failed: {result.stderr}")
        require("events=8" in result.stdout, "not all expected events fired")
        require((Path(str(output) + ".events.csv")).exists(), "event record missing")
    first_records = Path(str(outputs[0]) + ".events.csv").read_bytes()
    require(first_records == Path(str(outputs[1]) + ".events.csv").read_bytes(), "event variant sequence changed across identical seeded replays")
    require(b"step-" in first_records and b"door," in first_records and b"switch," in first_records, "event types or selected variants absent")
    require(outputs[0].read_bytes() == outputs[1].read_bytes(), "same-seed PCM WAV replay is not byte reproducible")
    if physics_enabled:
        physics_outputs = [root / "physics-a.wav", root / "physics-b.wav"]
        for output in physics_outputs:
            result = subprocess.run([binary, "physics-demo", scene_path, output, "240"], capture_output=True, text=True)
            require(result.returncode == 0, f"Jolt collision audio replay failed: {result.stderr}")
            require("collision_events=" in result.stdout, "Jolt replay did not report captured contacts")
            require(Path(str(output) + ".events.csv").exists(), "Jolt collision trace missing")
            require(Path(str(output) + ".physics.csv").exists(), "raw Jolt contact trace missing")
            require(b"impact.concrete,concrete,impact-concrete-" in Path(str(output) + ".events.csv").read_bytes(),
                    "concrete collision did not select its material-specific impact sound")
        require(physics_outputs[0].read_bytes() == physics_outputs[1].read_bytes(), "Jolt collision replay PCM is not reproducible")
        require(physics_outputs[0].stat().st_size > 64, "Jolt collision replay WAV is empty")
    raw = outputs[0].read_bytes()
    require(raw[:4] == b"RIFF" and raw[8:12] == b"WAVE", "mixer output is not WAV")
    offset = 12
    pcm = None
    while offset + 8 <= len(raw):
        kind, length = struct.unpack_from("<4sI", raw, offset)
        offset += 8
        if kind == b"data":
            pcm = array.array("f", raw[offset:offset+length])
            break
        offset += length + length % 2
    require(pcm is not None and len(pcm) == 4 * 48000 * 2, "wrong WAV sample count")
    if sys.byteorder == "big":
        pcm.byteswap()
    require(all(math.isfinite(x) and abs(x) <= 1 for x in pcm), "invalid stereo PCM values")
    require(max(map(abs, pcm)) > 0.02 and sum(x*x for x in pcm) / len(pcm) > 1e-6, "event replay has no audible signal")

    subprocess.run([binary, "set-bus", scene_path, "ambience", "0.35"], check=True)
    saved = json.loads(scene_path.read_text())
    require(abs(saved["audio"]["gains"][3] - 0.35) < 1e-9, "bus setting was not persisted")
