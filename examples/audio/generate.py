#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Create original synthetic PCM tones and a deterministic NACHTKERN scene."""
import argparse
import json
import math
from pathlib import Path
import struct
import wave

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("directory", type=Path)
args = parser.parse_args()
args.directory.mkdir(parents=True, exist_ok=True)

entities = []
for index, (name, frequency, position, seconds, bus) in enumerate((
        ("test-tone", 440, [-2, 0, -2], 0.25, "sfx"),
        ("test-air", 173, [2, 0, -2], 4, "ambience")), 1):
    with wave.open(str(args.directory / (name + ".wav")), "wb") as file:
        file.setparams((1, 2, 48000, 0, "NONE", "not compressed"))
        frames = int(seconds * 48000)
        file.writeframes(b"".join(struct.pack("<h", round(
            5000 * math.sin(math.tau * frequency * frame / 48000))) for frame in range(frames)))
    entities.append({"id": f"84000000-0000-4000-8000-{index:012d}", "name": name,
                     "transform": {"position": position, "rotation": [0, 0, 0, 1], "scale": [1, 1, 1]},
                     "audio_source": {"asset": name + ".wav", "loop": True, "stream": seconds > 1, "bus": bus}})

# Original synthetic one-shot events with deterministic, material-shaped spectra.
for surface, fundamental in (("concrete", 115), ("metal", 690), ("wood", 235), ("gravel", 370)):
    for variant in range(3):
        path = args.directory / f"step-{surface}-{variant}.wav"
        frames = 4800
        with wave.open(str(path), "wb") as file:
            file.setparams((1, 2, 48000, 0, "NONE", "not compressed"))
            samples = []
            for frame in range(frames):
                t = frame / 48000
                envelope = math.exp(-t * (17 if surface in ("metal", "wood") else 29))
                f = fundamental + variant * 13
                tone = math.sin(math.tau * f * t) + 0.32 * math.sin(math.tau * f * 2.71 * t)
                # The impulse/noise burst uses a deterministic integer hash sequence.
                seed = (sum(ord(char) for char in surface) + variant * 991 + frame * 1664525 + 1013904223) & 0xffffffff
                noise = ((seed >> 8) / 8388608.0) - 1.0
                value = max(-1, min(1, envelope * (0.52 * tone + 0.17 * noise)))
                samples.append(struct.pack("<h", round(14000 * value)))
            file.writeframes(b"".join(samples))
        # A separate short impact transient is used for collision events, not footsteps.
        path = args.directory / f"impact-{surface}-{variant}.wav"
        with wave.open(str(path), "wb") as file:
            file.setparams((1, 2, 48000, 0, "NONE", "not compressed"))
            samples = []
            for frame in range(2400):
                t = frame / 48000
                envelope = math.exp(-t * (90 if surface in ("concrete", "gravel") else 48))
                f = fundamental * (1.1 + 0.035 * variant)
                tone = math.sin(math.tau * f * t) + 0.22 * math.sin(math.tau * f * 3.17 * t)
                seed = (sum(ord(char) for char in surface) + variant * 1297 + frame * 22695477 + 1) & 0xffffffff
                noise = ((seed >> 8) / 8388608.0) - 1.0
                value = max(-1, min(1, envelope * (0.36 * tone + 0.23 * noise)))
                samples.append(struct.pack("<h", round(12000 * value)))
            file.writeframes(b"".join(samples))
entities.append({"id": "84000000-0000-4000-8000-000000000003", "name": "Listener",
                 "transform": {"position": [0, 0, 0], "rotation": [0, 0, 0, 1], "scale": [1, 1, 1]},
                 "audio_listener": {}})
# Additional original ambient loops used by the interactive industrial fixture.
for filename, frequency, duration in (("machine-hum.wav", 61, 8), ("ventilation.wav", 173, 8)):
    with wave.open(str(args.directory / filename), "wb") as file:
        file.setparams((1, 2, 48000, 0, "NONE", "not compressed"))
        file.writeframes(b"".join(struct.pack("<h", round(4100 * math.sin(math.tau * frequency * i / 48000)))
            for i in range(duration * 48000)))
(args.directory / "scene.json").write_text(json.dumps({"schema_version": 1, "audio": {"max_voices": 8},
                                                      "entities": entities}, indent=2) + "\n")
