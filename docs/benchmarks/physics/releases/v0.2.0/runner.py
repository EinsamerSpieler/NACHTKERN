#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Measure fixed-step Jolt cost and peak process RSS for deterministic body counts."""
import argparse
import csv
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import signal
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
PATTERN = re.compile(r"bodies=(\d+) ticks=(\d+) total_step_ms=([0-9.]+)")


def git(*args):
    return subprocess.check_output(["git", "-C", ROOT, *args], text=True).strip()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, default=ROOT / "build/release/nk-physics")
    parser.add_argument("--nk", type=Path, default=ROOT / "build/release/nk")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--ticks", type=int, default=600)
    parser.add_argument("--runs", type=int, default=3)
    parser.add_argument("--counts", type=int, nargs="+", default=[64, 256, 1024])
    parser.add_argument("--timeout", type=float, default=120)
    args = parser.parse_args()
    if not 1 <= args.ticks <= 36000 or not 1 <= args.runs <= 10 or args.timeout <= 0 or any(not 1 <= n <= 4096 for n in args.counts):
        parser.error("ticks, runs or body counts are outside supported limits")
    binary = args.binary.resolve(strict=True)
    nk = args.nk.resolve(strict=True)
    if subprocess.check_output([nk, "--version"], text=True).strip() != "0.2.0":
        parser.error("the nk binary must report version 0.2.0")
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=False)
    records = []
    raw_dir = output / "raw"
    raw_dir.mkdir()
    with tempfile.TemporaryDirectory(prefix="nk-physics-") as temp:
        for count in args.counts:
            scene = Path(temp) / f"bodies-{count}.json"
            subprocess.run([sys.executable, ROOT / "examples/physics/generate.py", scene, "--bodies", str(count)],
                           check=True, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
            for run in range(1, args.runs + 1):
                raw = raw_dir / f"bodies-{count}-run{run}.txt"
                with raw.open("wb") as stream:
                    process = subprocess.Popen([binary, scene, str(args.ticks)], stdout=stream, stderr=subprocess.STDOUT)
                    deadline = time.monotonic() + args.timeout
                    while True:
                        pid, status, usage = os.wait4(process.pid, os.WNOHANG)
                        if pid:
                            process.returncode = os.waitstatus_to_exitcode(status)
                            break
                        if time.monotonic() >= deadline:
                            process.send_signal(signal.SIGTERM)
                            try:
                                process.wait(timeout=5)
                            except subprocess.TimeoutExpired:
                                process.kill()
                                process.wait()
                            raise TimeoutError(f"physics run timed out: {raw}")
                        time.sleep(0.01)
                text = raw.read_text()
                if process.returncode:
                    raise RuntimeError(f"physics run failed: {raw}")
                match = PATTERN.search(text)
                if not match:
                    raise RuntimeError(f"physics run output was malformed: {raw}")
                bodies, ticks, total_ms = int(match[1]), int(match[2]), float(match[3])
                if bodies != count + 1 or ticks != args.ticks:
                    raise RuntimeError(f"physics run did not simulate the expected workload: {raw}")
                records.append({"dynamic_bodies": count, "total_bodies": bodies, "run": run,
                    "ticks": ticks, "total_step_ms": total_ms, "mean_tick_ms": total_ms / ticks,
                    "peak_rss_kib": usage.ru_maxrss, "raw": str(raw.relative_to(output))})
    with binary.open("rb") as stream:
        binary_sha256 = hashlib.file_digest(stream, "sha256").hexdigest()
    metadata = {"engine_version": "0.2.0", "commit": git("rev-parse", "HEAD"),
        "tracked_diff_sha256": hashlib.sha256(subprocess.check_output(["git", "-C", ROOT, "diff", "HEAD", "--binary"])).hexdigest(),
        "runner_sha256": hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),
        "binary_sha256": binary_sha256,
        "host": platform.platform(), "cpu": next((line.split(":", 1)[1].strip()
            for line in Path("/proc/cpuinfo").read_text().splitlines() if line.startswith("model name")), None),
        "ticks_per_run": args.ticks, "runs_per_count": args.runs,
        "fixture_generator_sha256": hashlib.sha256((ROOT / "examples/physics/generate.py").read_bytes()).hexdigest()}
    (output / "results.json").write_text(json.dumps({"metadata": metadata, "runs": records}, indent=2) + "\n")
    with (output / "results.csv").open("w", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=list(records[0]))
        writer.writeheader()
        writer.writerows(records)
    print(f"Physics benchmark recorded {len(records)} runs across {len(args.counts)} workloads in {output}")


if __name__ == "__main__":
    main()
