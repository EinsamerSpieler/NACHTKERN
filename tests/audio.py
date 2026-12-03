#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Exercise NK audio through the scene loader and measure actual mixer WAV samples."""
import array
import copy
import json
import math
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile

binary, generator, transport = map(Path, sys.argv[1:])


def check(condition, message):
    if not condition:
        raise AssertionError(message)


with tempfile.TemporaryDirectory(prefix="nk-audio-") as temporary:
    directory = Path(temporary)
    subprocess.run([sys.executable, generator, directory], check=True)
    subprocess.run([transport, directory / "test-tone.wav"], check=True)
    file = directory / "scene.json"
    initial = json.loads(file.read_text())
    output = directory / "mix.wav"

    def render(scene, seconds=1, succeeds=True):
        file.write_text(json.dumps(scene))
        result = subprocess.run([binary, "render", file, output, str(seconds)], capture_output=True)
        check((result.returncode == 0) == succeeds, result.stderr.decode())
        if not succeeds:
            return None
        wav = output.read_bytes()
        check(wav[:4] == b"RIFF" and wav[8:12] == b"WAVE", "expected RIFF WAV")
        offset = 12
        fmt, samples = None, None
        while offset + 8 <= len(wav):
            kind, length = struct.unpack_from("<4sI", wav, offset)
            offset += 8
            if kind == b"fmt ":
                fmt = struct.unpack_from("<HHI", wav, offset)
            if kind == b"data":
                samples = array.array("f", wav[offset:offset+length])
            offset += length + length % 2
        if sys.byteorder == "big":
            samples.byteswap()
        check(fmt == (3, 2, 48000), f"unexpected WAV format {fmt}")
        check(len(samples) == seconds * 96000, "unexpected frame count")
        check(all(math.isfinite(x) and abs(x) <= 1 for x in samples), "invalid PCM sample")
        return samples

    def rms(pcm, begin=0, end=None):
        segment = pcm[begin:end]
        return math.sqrt(sum(x * x for x in segment) / len(segment))

    def tone_at(pcm, frequency):
        def magnitude(channel):
            phase = math.tau * frequency / 48000
            sine = sum(sample * math.sin(phase * i) for i, sample in enumerate(channel))
            cosine = sum(sample * math.cos(phase * i) for i, sample in enumerate(channel))
            return math.hypot(sine, cosine) / len(channel)

        return max(magnitude(pcm[::2]), magnitude(pcm[1::2]))

    solo = copy.deepcopy(initial)
    del solo["entities"][1]
    source = solo["entities"][0]["audio_source"]
    source["spatial"] = False
    baseline = render(solo)
    check(rms(baseline) > 0.06 and rms(baseline, 72000) > 0.06, "loop did not play throughout")
    source["loop"] = False
    check(rms(render(solo), 72000) < 1e-5, "non-looping source did not stop")
    source["loop"] = True
    source["volume"] = 0.5
    check(abs(rms(render(solo)) / rms(baseline) - 0.5) < 0.02, "source gain mismatch")
    source["volume"] = 1
    solo["audio"]["gains"] = [0.5, 1, 0.5, 1, 1, 1]
    check(abs(rms(render(solo)) / rms(baseline) - 0.25) < 0.02, "master and SFX gains mismatch")
    del solo["audio"]["gains"]
    source["pitch"] = 2
    pitched = render(solo)
    check(tone_at(pitched, 880) > 0.045 and tone_at(pitched, 440) < 0.01, "pitch did not double")
    source["pitch"] = 1
    source["autoplay"] = False
    check(rms(render(solo)) < 1e-5, "disabled autoplay produced samples")
    source["autoplay"] = True

    mixed = render(initial, 6)
    check(tone_at(mixed, 440) > 0.01 and tone_at(mixed, 173) > 0.01, "missing source in mix")
    streamed_elsewhere = mixed[5 * 96000:]
    check(tone_at(streamed_elsewhere, 173) > 0.01, "stream did not loop past EOF")
    limited = copy.deepcopy(initial)
    limited["audio"]["max_voices"] = 1
    limited["entities"][0]["audio_source"]["priority"] = 255
    limited_pcm = render(limited)
    check(tone_at(limited_pcm, 440) > 0.01 and tone_at(limited_pcm, 173) < 0.001, "wrong virtualized voice")

    (directory / "bad.wav").write_bytes(b"invalid")
    for path in ("missing.wav", "bad.wav", "../outside.wav"):
        source["asset"] = path
        render(solo, succeeds=False)

    if ffmpeg := shutil.which("ffmpeg"):
        for extension in ("flac", "mp3"):
            path = directory / f"converted.{extension}"
            subprocess.run([ffmpeg, "-nostdin", "-v", "error", "-i", directory / "test-tone.wav", path], check=True)
            source["asset"] = path.name
            for streaming in (False, True):
                source["stream"] = streaming
                check(tone_at(render(solo), 440) > 0.035, f"{extension} decoding failed")
    else:
        print("FLAC and MP3 fixture conversion skipped because ffmpeg is unavailable")
