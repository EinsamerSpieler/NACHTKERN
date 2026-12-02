#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Plot measured DESCENT median-run p50 frame times for a baseline and release."""

import argparse
from collections import defaultdict
from html import escape
import json
import math
from pathlib import Path
import statistics

from descent import COUNTS, RESOLUTIONS


def series(results):
    groups = defaultdict(list)
    for row in results["runs"]:
        if row["status"] == "ok":
            groups[(row["instances"], row["width"], row["height"])].append(row)
    data = {}
    for key, rows in groups.items():
        numbers = {row["run"]: row["statistics"]["frametimes_ms"]["p50"] for row in rows}
        if len(numbers) >= 3 and all(math.isfinite(x) and x > 0 for x in numbers.values()):
            data[key] = statistics.median(numbers.values())
    if not data or results["metadata"].get("smoke"):
        raise ValueError("each report needs three measured runs per plotted configuration")
    return data


def render(baseline, release):
    old = series(baseline)
    new = series(release)
    if set(old) != set(new):
        raise ValueError("baseline and release must contain the same successful configurations")
    base_meta = baseline["metadata"]
    new_meta = release["metadata"]
    for key in ("host", "cpu", "settings"):
        if base_meta.get(key) != new_meta.get(key):
            raise ValueError(f"benchmark conditions differ in {key}")
    for key in ("gpu", "driver"):
        old_values = {row.get(key) for row in baseline["runs"] if row["status"] == "ok"}
        new_values = {row.get(key) for row in release["runs"] if row["status"] == "ok"}
        if old_values != new_values or len(old_values) != 1:
            raise ValueError(f"benchmark device differs in {key}")
    if base_meta.get("engine_version") == new_meta.get("engine_version"):
        raise ValueError("baseline and release engine versions must differ")
    values = [*old.values(), *new.values()]
    low = math.floor(math.log10(min(values)))
    high = max(low + 1, math.ceil(math.log10(max(values))) + 1)
    x0, x1, y0, y1 = 106, 944, 162, 468

    def x(count):
        return x0 + (x1 - x0) * COUNTS.index(count) / (len(COUNTS) - 1)

    def y(value):
        return y1 - (y1 - y0) * (math.log10(value) - low) / (high - low)

    colors = ("#8bd69d", "#d9d9db", "#ff667b")
    lines = [
        '<svg xmlns="http://www.w3.org/2000/svg" width="1060" height="690" viewBox="0 0 1060 690" role="img" aria-labelledby="title description">',
        f'<title id="title">NACHTKERN DESCENT: {escape(base_meta["engine_version"])} vs {escape(new_meta["engine_version"])}</title>',
        '<desc id="description">Median of three independent run p50 full frame times in milliseconds, comparing the recorded Vulkan baseline and release on a logarithmic axis. Solid lines and filled markers are the release. Dashed lines and open markers are the baseline.</desc>',
        '<rect width="1060" height="690" rx="18" fill="#0a0a0b"/>',
        '<g font-family="system-ui,sans-serif" fill="#f7f7f7">',
        '<text x="54" y="58" font-size="32" font-weight="700">NACHTKERN / DESCENT</text>',
        f'<text x="55" y="92" font-size="17" fill="#b8b8ba">Vulkan full-frame p50 · {escape(base_meta["engine_version"])} baseline vs {escape(new_meta["engine_version"])} release · milliseconds (log scale)</text>',
    ]
    for power in range(low, high + 1):
        tick = 10 ** power
        py = y(tick)
        lines.append(f'<path d="M{x0} {py:.2f}H{x1}" stroke="#373739"/>')
        lines.append(f'<text x="88" y="{py + 4:.2f}" text-anchor="end" font-size="13">{tick:g}</text>')
    for count in COUNTS:
        lines.append(f'<text x="{x(count):.2f}" y="492" text-anchor="middle" font-size="14">{count:,}</text>')
    lines.append('<text x="525" y="516" text-anchor="middle" font-size="13" fill="#b8b8ba">Visible model instances</text>')
    for index, ((width, height), color) in enumerate(zip(RESOLUTIONS, colors)):
        legend_x = 95 + index * 205
        lines.append(f'<text x="{legend_x}" y="550" font-size="14" fill="{color}">● {width} × {height}</text>')
        for dataset, style, radius, label in ((old, 'stroke-dasharray="6 5"', 5, "baseline"), (new, "", 5, "release")):
            previous = None
            for count in COUNTS:
                value = dataset[(count, width, height)]
                point = (x(count), y(value))
                pct = (new[(count, width, height)] / old[(count, width, height)] - 1) * 100
                title = (f'{label}: {base_meta["engine_version"] if label == "baseline" else new_meta["engine_version"]}, '
                         f'{width} × {height}, {count:,} instances: {value:.3f} ms; release delta {pct:+.1f}%')
                if previous:
                    lines.append(f'<path d="M{previous[0]:.2f} {previous[1]:.2f}L{point[0]:.2f} {point[1]:.2f}" stroke="{color}" stroke-width="2.2" {style}/>')
                fill = "#0a0a0b" if label == "baseline" else color
                lines.append(f'<circle cx="{point[0]:.2f}" cy="{point[1]:.2f}" r="{radius}" fill="{fill}" stroke="{color}" stroke-width="2"><title>{escape(title)}</title></circle>')
                previous = point
    lines.extend([
        f'<path d="M105 580H148" stroke="#ddd" stroke-width="2.5"/><circle cx="126" cy="580" r="4" fill="#eee"/><text x="160" y="585" font-size="14">{escape(new_meta["engine_version"])} release</text>',
        f'<path d="M280 580H323" stroke="#ddd" stroke-width="2.5" stroke-dasharray="6 5"/><circle cx="301" cy="580" r="4" fill="#0a0a0b" stroke="#eee" stroke-width="2"/><text x="335" y="585" font-size="14">{escape(base_meta["engine_version"])} baseline</text>',
        f'<text x="105" y="625" font-size="12" fill="#b8b8ba">{escape(str(next(iter({row.get("gpu") for row in baseline["runs"] if row["status"] == "ok"}), "")))} · {escape(str(next(iter({row.get("driver") for row in baseline["runs"] if row["status"] == "ok"}), "")))} · native offscreen Vulkan · identical settings</text>',
        '</g>', '</svg>'
    ])
    return "\n".join(lines) + "\n"


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path)
    parser.add_argument("release", type=Path)
    parser.add_argument("svg", type=Path)
    args = parser.parse_args()
    args.svg.write_text(render(json.loads(args.baseline.read_text()), json.loads(args.release.read_text())))
