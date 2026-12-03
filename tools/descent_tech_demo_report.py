#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Generate the industrial plant's standalone SVG performance report."""
import argparse
from html import escape
import json
from pathlib import Path
from statistics import median

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("results", type=Path)
parser.add_argument("svg", type=Path)
args = parser.parse_args()
data = json.loads(args.results.read_text())
cells = {}
for row in data["runs"]:
    cells.setdefault((row["height"], row["preset"]), []).append(row)
resolutions = sorted({key[0] for key in cells})
presets = ("low", "medium", "high", "ultra")
if not resolutions or any(len(cells.get((height, preset), [])) != 3 for height in resolutions for preset in presets):
    raise SystemExit("Expected three independent repeats per resolution and preset")
height = 160 + 126*len(resolutions)
svg = [f'<svg xmlns="http://www.w3.org/2000/svg" width="1000" height="{height}" viewBox="0 0 1000 {height}">',
       '<title>NACHTKERN DESCENT – Industrial Plant</title>',
       '<rect width="100%" height="100%" fill="#111215"/>',
       '<g font-family="sans-serif" fill="#e9ebef">',
       '<text x="36" y="52" font-size="30" font-weight="bold">NACHTKERN DESCENT · Industrial Plant</text>',
       '<text x="36" y="84" font-size="15">Median of three repeats · GPU Vulkan offscreen benchmark · lower frame time is better</text>',
       '<text x="118" y="119" font-size="13">PRESET</text><text x="325" y="119" font-size="13">FRAME P50</text>'
       '<text x="465" y="119" font-size="13">FRAME P95</text><text x="605" y="119" font-size="13">GPU P50</text>'
       '<text x="745" y="119" font-size="13">BATCHED FPS</text><text x="875" y="119" font-size="13">PEAK RSS</text>']
for n, resolution in enumerate(resolutions):
    y = 131 + n*126
    svg.append(f'<rect x="27" y="{y}" width="946" height="114" rx="8" fill="#22242a"/>')
    svg.append(f'<text x="43" y="{y+25}" font-size="15" fill="#ef5264">{resolution}p</text>')
    for i, preset in enumerate(presets):
        repeat = cells[resolution,preset]
        wall = [r["timing"]["frametimes_ms"] for r in repeat]
        gpu = [r["timing"]["gpu_execution_ms"]["p50"] for r in repeat if r["timing"]["gpu_execution_ms"]]
        values = (preset.title(), f'{median(r["p50"] for r in wall):.2f} ms',
                  f'{median(r["p95"] for r in wall):.2f} ms',
                  f'{median(gpu):.2f} ms' if gpu else 'Unavailable',
                  f'{median(r["throughput_fps"] for r in repeat):.1f}',
                  f'{median(r["peak_rss_kib"] for r in repeat)/1024:.1f} MiB')
        for x, value in zip((118,325,465,605,745,875),values):
            svg.append(f'<text x="{x}" y="{y+25+i*24}" font-size="14">{escape(value)}</text>')
gpu_name = escape(data["runs"][0]["gpu"]["device"])
svg.append(f'<text x="36" y="{height-18}" font-size="13" fill="#aeb4bf">{gpu_name} · three fixed camera stops per repeat</text>')
svg.append('</g></svg>')
args.svg.write_text("\n".join(svg)+"\n")
