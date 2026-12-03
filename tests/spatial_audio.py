#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Measure the native Steam Audio path using actual mixer captures."""
import json
from pathlib import Path
import math
import struct
import subprocess
import sys
import tempfile

binary, door_test, generator = map(Path, sys.argv[1:4])
capture_dir = Path(sys.argv[4]).resolve() if len(sys.argv) > 4 else None
if capture_dir:
    capture_dir.mkdir(parents=True, exist_ok=True)


def check(condition, message):
    if not condition:
        raise AssertionError(message)


with tempfile.TemporaryDirectory(prefix="nk-spatial-") as dirname:
    root = Path(dirname)
    subprocess.run([sys.executable, generator, root], check=True)
    subprocess.run([door_test, root / "test-tone.wav"], check=True)

    def entity(index, position, rotation=(0, 0, 0, 1), **fields):
        return {"id": f"85000000-0000-4000-8000-{index:012d}", "name": f"Fixture {index}",
                "transform": {"position": position, "rotation": rotation, "scale": [1, 1, 1]},
                **fields}

    def render(name, position=(-2, 0, -1), turn=False, door=None, quality="binaural",
               radiation=0, reverse_source=False, second=False, room=False):
        listener_rot = (0, 1, 0, 0) if turn else (0, 0, 0, 1)
        source_rot = (0, 1, 0, 0) if reverse_source else (0, 0, 0, 1)
        entities = [
            entity(1, (0, 0, 0), listener_rot, audio_listener={}),
            entity(2, position, source_rot, audio_source={"asset": "test-tone.wav", "directivity": radiation}),
        ]
        if second:
            entities.append(entity(3, (2, 0, -1), audio_source={"asset": "test-air.wav"}))
        if door is not None:
            entities.append(entity(4, (-1, 0 if door == "closed" else 3, -0.5),
                physics={"motion": "kinematic", "shape": "box", "dimensions": [0.1, 1, 0.8]},
                acoustic_material={"absorption": [0.1, 0.2, 0.4], "transmission": [0.12, 0.04, 0.01]}))
        if room:
            for axis in range(3):
                for side in (-1, 1):
                    center, dimensions = [0, 0, 0], [3, 3, 3]
                    center[axis] = 3 * side
                    dimensions[axis] = 0.1
                    index = 10 + axis * 2 + int(side == 1)
                    entities.append(entity(index, center,
                        physics={"motion": "static", "shape": "box", "dimensions": dimensions}))
        scene = root / "case.json"
        scene.write_text(json.dumps({"schema_version": 1, "audio": {"quality": quality}, "entities": entities}))
        wav = (capture_dir or root) / f"{name}.wav"
        result = subprocess.run([binary, "render", scene, wav, "2"], check=True, capture_output=True)
        check(b"unavailable" not in result.stderr, result.stderr.decode())
        data = wav.read_bytes()
        offset = data.index(b"data") + 8
        pcm = struct.unpack_from(f"<{(len(data)-offset)//4}f", data, offset)
        check(all(math.isfinite(x) and abs(x) <= 1 for x in pcm), "invalid spatial sample")
        return pcm

    def rms(pcm, channel=None, start=0.05, end=0.22):
        samples = pcm[2 * int(start * 48000):2 * int(end * 48000)]
        if channel is not None:
            samples = samples[channel::2]
        return math.sqrt(sum(x * x for x in samples) / len(samples))

    left = render("left")
    right = render("right", (2, 0, -1))
    turned = render("turned", turn=True)
    check(rms(left, 0) > 1.15 * rms(left, 1), "left-ear dominance missing")
    check(rms(right, 1) > 1.15 * rms(right, 0), "right-ear dominance missing")
    check(rms(turned, 1) > 1.15 * rms(turned, 0), "camera turn did not swap ears")
    far = render("far", (-8, 0, -4))
    check(rms(far) < 0.45 * rms(left), "distance did not attenuate")
    closed = render("door-closed", door="closed")
    opened = render("door-open", door="open")
    check(rms(closed) < 0.4 * rms(opened) and rms(opened) > 0.9 * rms(left), "door transmission mismatch")
    front = render("facing", (0, 0, -2), radiation=0.5, reverse_source=True)
    back = render("away", (0, 0, -2), radiation=0.5)
    check(rms(front) > 5 * rms(back), "source directivity mismatch")
    dry = render("room-dry", room=True)
    wet = render("room-wet", quality="room", room=True)
    check(rms(wet, start=0.33, end=0.6) > max(0.00005, rms(dry, start=0.33, end=0.6) * 2),
          "room profile has no measurable decay tail")
    simultaneous = render("two-voices", second=True)
    check(rms(simultaneous, start=0.5, end=0.8) > 0.01, "second voice did not reach mix")
    print(f"left L/R={rms(left, 0)/rms(left, 1):.2f}; right R/L={rms(right, 1)/rms(right, 0):.2f}; "
          f"closed/open={rms(closed)/rms(opened):.3f}; far/near={rms(far)/rms(left):.3f}; "
          f"wet tail RMS={rms(wet, start=0.33, end=0.6):.6f}")
