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
entities.append({"id": "84000000-0000-4000-8000-000000000003", "name": "Listener",
                 "transform": {"position": [0, 0, 0], "rotation": [0, 0, 0, 1], "scale": [1, 1, 1]},
                 "audio_listener": {}})
(args.directory / "scene.json").write_text(json.dumps({"schema_version": 1, "audio": {"max_voices": 8},
                                                      "entities": entities}, indent=2) + "\n")
