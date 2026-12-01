#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Plot measured DESCENT median-run p50 frame times as a standalone SVG."""

import argparse
from collections import defaultdict
from html import escape
import json
import math
from pathlib import Path
import statistics

from descent import COUNTS, RESOLUTIONS


def render(results):
    groups = defaultdict(list)
    for row in results["runs"]:
        if row["status"] == "ok":
            groups[(row["instances"], row["width"], row["height"])].append(row)
    data = {}
    hosts = set()
    for key, rows in groups.items():
        numbers = {row["run"]: row["statistics"]["frametimes_ms"]["p50"] for row in rows}
        if len(numbers) >= 3 and all(math.isfinite(x) and x > 0 for x in numbers.values()):
            data[key] = statistics.median(numbers.values())
            hosts.update(row["gpu"] for row in rows)
    if not data or results["metadata"]["smoke"]:
        raise ValueError("the report requires three measured runs per plotted configuration")
    low = math.floor(math.log10(min(data.values())))
    high = max(low + 1, math.ceil(math.log10(max(data.values()))))
    x0, x1, y0, y1 = 102, 930, 150, 500

    def x(count):
        return x0 + (x1 - x0) * COUNTS.index(count) / (len(COUNTS) - 1)

    def y(value):
        return y1 - (y1 - y0) * (math.log10(value) - low) / (high - low)

    lines = [
        '<svg xmlns="http://www.w3.org/2000/svg" width="1000" height="625" viewBox="0 0 1000 625" role="img" aria-labelledby="title description">',
        '<title id="title">NACHTKERN DESCENT Vulkan scaling</title>',
        '<desc id="description">Median across independent runs of p50 full frame time in milliseconds on a logarithmic axis. Missing configurations are marked unavailable.</desc>',
        '<rect width="1000" height="625" rx="18" fill="#0a0a0b"/>',
        '<g font-family="system-ui,sans-serif" fill="#f7f7f7">',
        '<text x="54" y="58" font-size="32" font-weight="700">NACHTKERN / DESCENT</text>',
        '<text x="55" y="92" font-size="17" fill="#b8b8ba">Vulkan scaling · full frame p50 · median of independent runs</text>',
        '<text x="102" y="132" font-size="13" fill="#b8b8ba">Milliseconds per frame (log scale)</text>',
    ]
    for power in range(low, high + 1):
        tick = 10 ** power
        py = y(tick)
        lines.append(f'<path d="M{x0} {py:.2f}H{x1}" stroke="#373739"/>')
        lines.append(f'<text x="87" y="{py + 4:.2f}" text-anchor="end" font-size="13">{tick:g}</text>')
    for count in COUNTS:
        lines.append(f'<text x="{x(count):.2f}" y="527" text-anchor="middle" font-size="14">{count:,}</text>')
    lines.append('<text x="516" y="550" text-anchor="middle" font-size="13" fill="#b8b8ba">Visible model instances</text>')
    for index, ((width, height), color) in enumerate(zip(RESOLUTIONS, ("#8bd69d", "#d9d9db", "#ff667b"))):
        legend = 104 + index * 190
        lines.append(f'<text x="{legend}" y="579" font-size="14" fill="{color}">● {width} × {height}</text>')
        previous = None
        for count in COUNTS:
            value = data.get((count, width, height))
            if value is None:
                lines.append(f'<text x="{x(count) - 16 + index * 16:.2f}" y="514" text-anchor="middle" fill="{color}">×</text>')
                previous = None
                continue
            point = (x(count), y(value))
            if previous:
                lines.append(f'<path d="M{previous[0]:.2f} {previous[1]:.2f}L{point[0]:.2f} {point[1]:.2f}" stroke="{color}" stroke-width="2.5"/>')
            lines.append(f'<circle cx="{point[0]:.2f}" cy="{point[1]:.2f}" r="5" fill="{color}"><title>{width} × {height}, {count:,} instances: {value:.3f} ms</title></circle>')
            previous = point
    footer = f"{', '.join(sorted(hosts))} · native offscreen resolution · × unavailable"
    lines.extend([f'<text x="104" y="606" font-size="12" fill="#b8b8ba">{escape(footer)}</text>', '</g>', '</svg>'])
    return "\n".join(lines) + "\n"


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("results", type=Path)
    parser.add_argument("svg", type=Path)
    args = parser.parse_args()
    args.svg.write_text(render(json.loads(args.results.read_text())))
