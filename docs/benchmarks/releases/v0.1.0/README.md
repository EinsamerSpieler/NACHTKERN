# DESCENT v0.1.0 measurement archive

`results.json` and `results.csv` contain the 45 successful matrix measurements. `runs/` preserves the raw per-frame reports for all three runs in each configuration. `screenshots/` contains the real Vulkan framebuffer visibility capture for each of the 15 instance-count/resolution pairs. `runner.py` and `report.py` are the exact archived measurement and SVG generator sources. Decompress `measured-source.patch.gz` to recover the tracked source diff whose SHA-256 is recorded as `tracked_diff_sha256` in the run metadata; apply it to `base_commit` to reproduce that tree state. `SHA256SUMS` verifies every archived data file.

The executable digest and exact engine base commit are recorded in `results.json`. The benchmark executable is not included; build it from that commit with the pinned Filament dependency and the `linux-gpu-release` preset.
