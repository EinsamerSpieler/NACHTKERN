#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Generate and run the local DESCENT Vulkan scaling matrix on Linux."""

import argparse
import csv
import hashlib
import json
import math
import os
from pathlib import Path
import platform
import shutil
import signal
import statistics
import subprocess
import time

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
MODEL = ROOT / "examples/reference/models"
COUNTS = (9, 100, 1000, 10000, 50000)
RESOLUTIONS = ((1920, 1080), (2560, 1440), (3840, 2160))
CAMERA = "60000000-0000-4000-8000-000000000000"
SERIES = ("frametimes_ms", "caller_cpu_ms", "after_end_frame_until_completion_ms", "gpu_execution_ms")


def dump(path, value):
    path.write_text(json.dumps(value, indent=2, allow_nan=False) + "\n")


def grid(count):
    columns = math.ceil(math.sqrt(count * 16 / 9)) if count != 9 else 3
    rows = math.ceil(count / columns)
    height = max(rows, columns * 9 / 16) + 2
    return columns, rows, height


def centers(count):
    columns, rows, _ = grid(count)
    for index in range(count):
        yield (index % columns - (columns - 1) / 2, (rows - 1) / 2 - index // columns)


def make_scene(directory, count):
    directory.mkdir()
    for name in ("block.gltf", "block.bin", "checker.png"):
        shutil.copyfile(MODEL / name, directory / name)
    entities = [{
        "id": CAMERA, "name": "Scaling camera",
        "transform": {"position": [0, 0, 5], "rotation": [0, 0, 0, 1], "scale": [1, 1, 1]},
        "camera": {"projection": "orthographic", "fov_degrees": 60,
                   "ortho_height": grid(count)[2], "near": 0.1, "far": 20},
    }]
    for index, (x, y) in enumerate(centers(count), 1):
        entities.append({
            "id": f"60000000-0000-4000-8000-{index:012x}", "asset": "block.gltf", "name": f"Block {index}",
            "transform": {"position": [x, y, 0], "rotation": [0, 0, 0, 1],
                          "scale": [0.72, 0.72, 0.72]},
        })
    path = directory / "scene.json"
    path.write_text(json.dumps({"schema_version": 1, "entities": entities}, separators=(",", ":")))
    return path


def memory_kib(path, field):
    for line in path.read_text().splitlines():
        if line.startswith(field + ":"):
            return int(line.split()[1])
    return None


def run(argv, prefix, timeout, ram_limit_kib):
    stdout = prefix.with_suffix(".stdout")
    stderr = prefix.with_suffix(".stderr")
    deadline = time.monotonic() + timeout
    reason = None
    rss = None
    with stdout.open("wb") as out, stderr.open("wb") as err:
        with subprocess.Popen(argv, stdout=out, stderr=err, start_new_session=True) as process:
            status = None
            try:
                while True:
                    pid, wait_status, usage = os.wait4(process.pid, os.WNOHANG)
                    if pid:
                        status = wait_status
                        break
                    try:
                        rss = memory_kib(Path(f"/proc/{process.pid}/status"), "VmRSS") or rss
                        available = memory_kib(Path("/proc/meminfo"), "MemAvailable")
                        if rss is not None and rss > ram_limit_kib:
                            reason = "process RSS safety limit"
                        if available is not None and available < 1024 * 1024:
                            reason = "host available RAM safety limit"
                    except FileNotFoundError:
                        pass
                    if time.monotonic() >= deadline:
                        reason = "timeout"
                    if reason:
                        break
                    time.sleep(0.05)
            finally:
                if status is None:
                    try:
                        os.killpg(process.pid, signal.SIGKILL)
                    except ProcessLookupError:
                        pass
                    _, status, usage = os.wait4(process.pid, 0)
                process.returncode = os.waitstatus_to_exitcode(status)
    if reason or process.returncode:
        raise RuntimeError(f"{reason or f'exit {process.returncode}'} ({stderr.name})")
    report = next(json.loads(line) for line in reversed(stdout.read_text().splitlines()) if line.startswith("{"))
    report["last_sampled_rss_kib"] = rss
    report["peak_rss_kib"] = usage.ru_maxrss
    dump(prefix.with_suffix(".json"), report)
    return report


def visibility(png, count, width, height):
    with Image.open(png) as image:
        if image.size != (width, height):
            raise ValueError(f"unexpected dimensions for {png}")
        pixels = image.convert("RGB")
        sky = pixels.getpixel((0, 0))
        scale = height / grid(count)[2]
        visible = 0
        for x, y in centers(count):
            center = pixels.getpixel((int(width / 2 + x * scale), int(height / 2 - y * scale)))
            visible += max(abs(a - b) for a, b in zip(center, sky)) >= 8
        return visible


def summary(samples):
    values = sorted(x for x in samples if x is not None)
    if not values:
        return None
    result = {"samples": len(values), "mean": statistics.fmean(values),
              "min": values[0], "max": values[-1]}
    for percentile in (50, 95, 99):
        result[f"p{percentile}"] = values[math.ceil(len(values) * percentile / 100) - 1]
    return result


def export(output, metadata, rows):
    dump(output / "results.json", {"metadata": metadata, "runs": rows})
    table = []
    for row in rows:
        entry = {key: value for key, value in row.items() if key != "statistics"}
        for series, values in row.get("statistics", {}).items():
            for stat, value in (values or {}).items():
                entry[f"{series}_{stat}"] = value
        table.append(entry)
    fields = sorted(set().union(*(row.keys() for row in table)))
    with (output / "results.csv").open("w", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=fields, restval="unavailable")
        writer.writeheader()
        writer.writerows({key: "unavailable" if value is None else value for key, value in row.items()}
                         for row in table)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--nk", type=Path, default=ROOT / "build/gpu-release/nk")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--smoke", action="store_true")
    parser.add_argument("--instances", type=int, choices=COUNTS, nargs="+", default=COUNTS)
    parser.add_argument("--timeout", type=float, default=180)
    parser.add_argument("--ram-limit-mib", type=int, default=8192)
    args = parser.parse_args()
    if args.timeout <= 0 or args.ram_limit_mib <= 0:
        parser.error("limits must be positive")
    args.nk = args.nk.resolve(strict=True)
    args.output = args.output.resolve()
    args.output.mkdir(parents=True, exist_ok=False)
    read_git = lambda *options: subprocess.check_output(["git", "-C", ROOT, *options])
    version = subprocess.check_output([args.nk, "--version"], text=True).strip()
    model = json.loads((MODEL / "block.gltf").read_text())
    primitives = [primitive for mesh in model["meshes"] for primitive in mesh["primitives"]]
    if any(primitive.get("mode", 4) != 4 for primitive in primitives):
        raise ValueError("the scaling fixture must use indexed triangle lists")
    triangles = sum(model["accessors"][p["indices"]]["count"] // 3 for p in primitives)
    with args.nk.open("rb") as binary:
        binary_digest = hashlib.file_digest(binary, "sha256").hexdigest()
    metadata = {
        "benchmark_version": 1, "engine_version": version, "base_commit": read_git("rev-parse", "HEAD").decode().strip(),
        "tracked_diff_sha256": hashlib.sha256(read_git("diff", "HEAD", "--binary")).hexdigest(),
        "runner_sha256": hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),
        "nk_sha256": binary_digest,
        "host": platform.platform(), "cpu": next((line.split(":", 1)[1].strip()
            for line in Path("/proc/cpuinfo").read_text().splitlines() if line.startswith("model name")), None),
        "settings": {"filament": "1.81.0", "arena_mib": {"low_level": 192, "minimum_command": 32,
                     "render_pass": 64, "frame_commands": 24, "handles": 64}, "backend": "Vulkan", "offscreen": True, "upscaling": False,
                     "vsync": False, "camera": "orthographic", "fixture": "block.gltf", "shadow_light": True},
        "smoke": args.smoke, "timeout_seconds": args.timeout, "rss_limit_mib": args.ram_limit_mib,
    }
    rows = []
    for count in dict.fromkeys(args.instances):
        scene = make_scene(args.output / str(count), count)
        resolutions = RESOLUTIONS[:1] if args.smoke else RESOLUTIONS
        for width, height in resolutions:
            def command(mode):
                return [str(args.nk), *mode, str(scene), "--descent", "--camera", CAMERA,
                        "--width", str(width), "--height", str(height)]
            settings = (args.timeout, args.ram_limit_mib * 1024)
            base = args.output / f"{count}-{width}x{height}"
            png = base.with_suffix(".png")
            common = {"instances": count, "width": width, "height": height,
                      "source_triangles": count * triangles, "triangles_per_instance": triangles,
                      "materials": len(model["materials"]), "unique_assets": 1}
            try:
                shot = run([*command(("scene", "render")), "--output", str(png)],
                           base.with_name(base.name + "-capture"), *settings)
                seen = visibility(png, count, width, height)
                if (shot["unique_assets"] != 1 or shot["assets"][0]["instances"] != count or
                        shot["assets"][0]["materials"] != common["materials"] or seen != count):
                    raise ValueError(f"visibility or asset mismatch ({seen}/{count} centers)")
                common.update(visible_instances=seen, screenshot=png.name,
                              gpu=shot["gpu"]["device"], cpu=metadata["cpu"], driver=shot["gpu"].get("driver_info", shot["gpu"]["driver_version_raw"]))
            except (RuntimeError, ValueError, OSError) as exc:
                rows.append(dict(common, status="capture_failed", reason=str(exc)))
                export(args.output, metadata, rows)
                print(f"{base.name}: capture failed", flush=True)
                continue
            completed = 0
            for index in range(1, 2 if args.smoke else 4):
                prefix = base.with_name(f"{base.name}-run{index}")
                try:
                    report = run([*command(("benchmark",)), "--frames", "4" if args.smoke else "120",
                                  "--warmup", "2" if args.smoke else "30"], prefix, *settings)
                    heaps = report["device_local_heap_estimates"]
                    rows.append(dict(common, run=index, status="ok", raw=prefix.with_suffix(".json").name,
                        throughput_fps=report["throughput_fps"], peak_rss_kib=report["peak_rss_kib"],
                        last_sampled_rss_kib=report["last_sampled_rss_kib"],
                        estimated_device_local_bytes=sum(h["estimated_usage_bytes"] for h in heaps) if heaps else None,
                        statistics={name: summary(report[name]) for name in SERIES}))
                    completed += 1
                except (RuntimeError, ValueError, OSError) as exc:
                    rows.append(dict(common, run=index, status="measurement_failed", reason=str(exc)))
                export(args.output, metadata, rows)
            print(f"{base.name}: {completed}/{1 if args.smoke else 3} runs, {seen} visible", flush=True)
    return int(any(row["status"] != "ok" for row in rows))


if __name__ == "__main__":
    raise SystemExit(main())
