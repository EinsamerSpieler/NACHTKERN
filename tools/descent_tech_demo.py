#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Capture and measure the industrial plant separately from DESCENT scaling."""
import argparse
import csv
import hashlib
import json
from pathlib import Path
import platform
import statistics
import subprocess

from descent import run

ROOT = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("binary", type=Path)
parser.add_argument("output", type=Path)
parser.add_argument("--captures-only", action="store_true")
parser.add_argument("--frames", type=int, default=120)
args = parser.parse_args()
out = args.output.resolve()
out.mkdir(parents=True, exist_ok=True)
binary = args.binary.resolve()
subprocess.run(["python3", ROOT/"examples/tech-demo/generate.py", out], check=True, timeout=30)
scene = json.loads((out/"plant.json").read_text())
cameras = json.loads((out/"cameras.json").read_text())
emergency = json.loads(json.dumps(scene))
emergency["rendering"]["lights"] = [light for light in scene["rendering"]["lights"]
                                   if light["name"].startswith("Emergency")]
emergency["rendering"]["environment_intensity"] = 18
(out/"emergency.json").write_text(json.dumps(emergency)+"\n")
resolutions = [(1920,1080), (2560,1440), (3840,2160)]
presets = ("low","medium","high","ultra")


def command(action, scene_path, view, width, height):
    return [binary, *action, scene_path, "--camera", cameras[view],
            "--width", str(width), "--height", str(height)]


for view in ("corridor","control","machine","storage","flashlight","emergency"):
    for width,height in resolutions[:2]:
        stem = out/f"{view}-{width}x{height}"
        variant = "emergency.json" if view == "emergency" else "plant.json"
        camera = "corridor" if view == "flashlight" else "exit" if view == "emergency" else view
        run([*command(("scene","render"), out/variant, camera,width,height),
             "--output", str(stem)+".png", "--flashlight", "on" if view == "flashlight" else "off"],
            stem, 45, 4*1024*1024)
print("12 Vulkan captures completed", flush=True)
if args.captures_only:
    raise SystemExit


def stats(series):
    values = sorted(x for x in series if x is not None)
    if not values:
        return None
    def percentile(p):
        return values[(len(values)*p+99)//100-1]
    return dict(mean=statistics.mean(values), minimum=values[0], maximum=values[-1],
                p50=percentile(50), p95=percentile(95), p99=percentile(99), count=len(values))


model_instances = [e["asset"] for e in scene["entities"] if "asset" in e]
triangles = {}
for path in set(model_instances):
    gltf = json.loads((out/path).read_text())
    triangles[path] = sum(gltf["accessors"][p["attributes"]["POSITION"]]["count"]//3
                          for mesh in gltf["meshes"] for p in mesh["primitives"])
metadata = dict(protocol="industrial-fixed-stops-v1", mode="serial offscreen renders and separate batched throughput",
                camera_stops=["corridor","machine","storage"], frames_per_stop=args.frames, warmup_frames_per_stop=30,
                version=subprocess.check_output([binary,"--version"],text=True).strip(),
                commit=subprocess.check_output(["git","rev-parse","HEAD"],text=True,cwd=ROOT).strip(),
                tracked_diff_sha256=hashlib.sha256(subprocess.check_output(["git","diff","HEAD"],cwd=ROOT)).hexdigest(),
                binary_sha256=hashlib.sha256(binary.read_bytes()).hexdigest(),
                platform=platform.platform(), cpu=next((line.split(":",1)[1].strip()
                    for line in Path("/proc/cpuinfo").read_text().splitlines() if line.startswith("model name")), None),
                scene_sha256=hashlib.sha256((out/"plant.json").read_bytes()).hexdigest(),
                asset_instances=len(model_instances), scene_triangles=sum(triangles[p] for p in model_instances),
                visible_instances=None, draw_calls=None, interactive_throughput=None,
                physics_audio="Measured separately in fixed-tick replay; not included in raster frame samples")
rows = []
for width,height in resolutions:
    for preset in presets:
        scene["rendering"]["preset"] = preset
        variant = out/f"preset-{preset}.json"
        variant.write_text(json.dumps(scene)+"\n")
        for repeat in range(1,4):
            reports = []
            for view in metadata["camera_stops"]:
                stem = out/f"bench-{width}x{height}-{preset}-{repeat}-{view}"
                reports.append(run([*command(("benchmark",),variant,view,width,height),
                                    "--frames",str(args.frames),"--warmup","30","--flashlight","off"],
                                   stem,60,4*1024*1024))
            sample_keys = ("frametimes_ms","caller_cpu_ms","gpu_execution_ms","after_end_frame_until_completion_ms")
            rows.append(dict(width=width,height=height,preset=preset,repeat=repeat,
                             timing={key:stats([frame for r in reports for frame in r[key]]) for key in sample_keys},
                             throughput_fps=3/sum(1/r["throughput_fps"] for r in reports),
                             peak_rss_kib=max(r["peak_rss_kib"] for r in reports),
                             sampled_rss_kib=[r["last_sampled_rss_kib"] for r in reports],
                             device_local_heap_estimates=[r["device_local_heap_estimates"] for r in reports],
                             gpu=reports[0]["gpu"]))
        print(f"{width}x{height} {preset}: 3 repeats complete", flush=True)
(out/"results.json").write_text(json.dumps(dict(metadata=metadata,runs=rows),indent=2)+"\n")
with (out/"results.csv").open("w", newline="") as stream:
    keys = ("width","height","preset","repeat","throughput_fps","peak_rss_kib")
    writer = csv.writer(stream, lineterminator="\n")
    writer.writerow([*keys,*(f"{key}_{field}" for key in sample_keys
                             for field in ("mean","minimum","maximum","p50","p95","p99","count"))])
    for row in rows:
        writer.writerow([*(row[k] for k in keys),*((row["timing"][key] or {}).get(field)
                         for key in sample_keys for field in ("mean","minimum","maximum","p50","p95","p99","count"))])
