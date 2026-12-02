# NACHTKERN DESCENT

## v0.1.0 release comparison

`releases/v0.1.0/` contains the complete 0.1.0 repeat: result JSON and CSV, per-run JSON sample arrays, actual visibility captures, and SHA-256 manifest. The historical 0.0.2 baseline remains unchanged in `performance-data.json` (also retained as `results.json`). `performance.svg` overlays both versions using the median of the three run-level p50 full-frame times. The report generator refuses to plot if hardware, driver, host, settings, or successful configuration coverage differs.

The recorded measurement host was CachyOS x86-64, AMD Ryzen 7 5800X, Radeon RX 9070 GRE, Mesa RADV 26.3.1-arch3.5. Both datasets use Filament 1.81.0, Vulkan offscreen rendering, identical 192/32/64/24/64 MiB arena values, the same orthographic cube fixture, shadow light, and no dynamic scaling or vsync. Each configuration used 30 warmup frames, 120 serialized samples, and 120 additional throughput frames. Each resolution and load has three independent runs. The 0.1.0 runner additionally records its executable digest and exact build identity.

Each cell below is `0.0.2 → 0.1.0 p50 (delta)`, in milliseconds. Values are the median of the three run-level p50 values; delta is relative change, so a positive value is slower.

| Visible instances | 1920 × 1080 | 2560 × 1440 | 3840 × 2160 |
|---:|---:|---:|---:|
| 9 | 0.281 → 0.282 (+0.3%) | 0.382 → 0.380 (−0.4%) | 0.688 → 0.689 (+0.1%) |
| 100 | 0.411 → 0.411 (+0.0%) | 0.528 → 0.526 (−0.4%) | 0.889 → 0.890 (+0.1%) |
| 1,000 | 1.412 → 1.421 (+0.6%) | 1.576 → 1.574 (−0.2%) | 2.019 → 2.030 (+0.5%) |
| 10,000 | 12.852 → 12.841 (−0.1%) | 13.113 → 13.018 (−0.7%) | 13.533 → 13.484 (−0.4%) |
| 50,000 | 78.595 → 79.190 (+0.8%) | 78.821 → 82.833 (+5.1%) | 79.722 → 78.737 (−1.2%) |

These are observed medians from one recorded host. The 5.1% change at 50,000 instances and 1440p is reported as measured; this matrix does not estimate cross-run confidence intervals or establish statistical significance. CPU, GPU and submit-to-completion series remain available in raw reports, with unavailable GPU timestamps represented as null.

To reproduce the release measurements after building the graphics Release preset, use a fresh output directory:

```sh
python3 tools/descent.py --smoke --instances 9 100 1000 10000 50000 --output artifacts/descent/v010-smoke
python3 tools/descent.py --output artifacts/descent/v010-repeat --timeout 240 --ram-limit-mib 8192
python3 tools/descent_report.py docs/benchmarks/performance-data.json artifacts/descent/v010-repeat/results.json artifacts/descent/performance-v010.svg
```

The original v0.1.0 SVG remains archived at `releases/v0.1.0/performance.svg`. Its smoke matrix confirmed scene construction and framebuffer visibility at 1080p for all five instance counts; it was not included in the plotted measurements.

Build the `linux-gpu-release` preset, then run the matrix on a quiet Linux host with hardware Vulkan, Python 3.11+ and Pillow. Use a fresh output directory for each invocation.

```sh
python3 tools/descent.py --smoke --output artifacts/descent/check
python3 tools/descent.py --output artifacts/descent/matrix --timeout 240
python3 tools/descent_report.py artifacts/descent/matrix/results.json docs/benchmarks/performance.svg
```

The smoke pass renders each load at 1080p and takes four samples after two warmup frames. The full matrix uses three independent processes for each of the fifteen configurations. Each process runs 30 warmup frames, takes 120 serialized samples, then submits another 120 frames with a fence after every eight accepted frames and at the end. Screenshots come from separate Vulkan framebuffer readback processes. All resolutions are native offscreen targets, with no dynamic scaling or presentation.

Each deterministic scene puts identical, independently placed textured cubes in an orthographic grid, with an empty border and gaps between cubes. The 9-instance point is the scaling baseline. The original, differently composed 9-instance room and its historical results stay under `examples/reference` and `docs/evidence/v002`. The runner reads the index count directly from the asset and verifies material and instance counts with the engine. A screenshot check samples each projected instance center against the sky. Each verified cube contributes visible pixels. The twelve source triangles per cube include back-facing triangles. They do not measure rasterized primitives or shadow and other secondary passes. One source mesh, material definition and texture are reused. Filament can allocate a distinct material instance per placement.

The existing `frametimes_ms` is wall time around render submission and the completion fence. `caller_cpu_ms` is active thread CPU during begin/render/end and excludes backend worker threads. `after_end_frame_until_completion_ms` starts after Filament's API endFrame returns and ends at the completion fence. It includes driver and queue work. `gpu_execution_ms` uses Filament's raw GPU frame history, matched to a submission by its monotonic beginFrame timestamp. Unmatched samples are null. Throughput is accepted frames per second in the separate batched pass, including the final fence. It is not the reciprocal of the serialized frame percentile. Percentiles use nearest rank.

RSS is the last available Linux /proc sample and peak RSS is returned by wait4 for each benchmark process. The optional VK_EXT_memory_budget reading samples estimated usage and budget for each device-local heap after the serialized pass. It is neither a peak nor an exact allocation total. JSON uses null and CSV uses `unavailable` when a measurement cannot be obtained. The runner stops a child process group when its deadline expires, the sampled RSS exceeds its configured ceiling, or available host RAM falls below 1 GiB. Renderer errors are preserved in stderr and the summary records failed runs. Limits cannot prevent every failure during a sudden allocation spike.

DESCENT uses explicit Filament arena sizes via `--descent` for fair comparison across loads. Normal rendering retains its SDK defaults. Results identify the build with the base commit, measured source diff digest and executable hash. Raw sample arrays, logs, screenshots and generated scenes live in the run directory. The SVG uses the median of independent run p50 frame times. Missing cells are marked unavailable.

## v0.2.0 release comparison

`releases/v0.2.0/` contains the complete 0.2.0 rerun: aggregate JSON and CSV, all 45 independent run reports and sample arrays, logs, generated deterministic scenes, and 15 actual Vulkan framebuffer screenshots with visibility checks. `SHA256SUMS` covers the archived files. The unchanged historical baseline is `../performance-data.json`; v0.1.0 JSON/CSV/raw records and its original SVG remain under `releases/v0.1.0/`. The public `performance.svg` now compares the baseline against v0.2.0.

The v0.2.0 run used the same host, Filament, Vulkan backend, model, arena settings, camera, no-vsync/no-upscaling configuration, warmup and sample counts as v0.1.0. The report generator checked matching host, CPU, GPU, driver, rendering settings, and all 15 successful configurations before writing the chart. Each configuration has three independent runs; each run measured 120 serialized frames after 30 warmup frames and a separate throughput series. All 45 runs reported the requested visible instance count and all 15 real Vulkan screenshots passed the projected-center visibility test. GPU execution timing matched 118 of 120 frame submissions in every run; unmatched timestamps remain unavailable rather than inferred. CPU-thread time, submit-to-completion time, full-frame time, throughput, process RAM, and estimated local-device-heap use remain in the detailed JSON/CSV outputs.

The comparison table shows `0.0.2 → 0.2.0` full-frame p50 in milliseconds. Each release value is the median of the three run-level p50s; percentages are measured change from the preserved baseline. A positive change is slower. These are observations on one machine, not a significance test.

| Visible instances | 1920 × 1080 | 2560 × 1440 | 3840 × 2160 |
|---:|---:|---:|---:|
| 9 | 0.281 → 0.283 (+0.5%) | 0.382 → 0.381 (−0.1%) | 0.688 → 0.689 (+0.2%) |
| 100 | 0.411 → 0.413 (+0.3%) | 0.528 → 0.531 (+0.5%) | 0.889 → 0.889 (+0.1%) |
| 1,000 | 1.412 → 1.406 (−0.4%) | 1.576 → 1.568 (−0.6%) | 2.019 → 2.015 (−0.2%) |
| 10,000 | 12.852 → 12.766 (−0.7%) | 13.113 → 12.880 (−1.8%) | 13.533 → 13.388 (−1.1%) |
| 50,000 | 78.595 → 78.869 (+0.3%) | 78.821 → 78.595 (−0.3%) | 79.722 → 79.001 (−0.9%) |

The recorded host is CachyOS x86-64, AMD Ryzen 7 5800X, Radeon RX 9070 GRE, Mesa RADV 26.3.1-arch3.5. Both release repeats use Filament 1.81.0. Keep historical data as-is; do not overwrite `performance-data.json` or the v0.1.0 archive when collecting a new release.

The original single-version report has been replaced by the baseline-to-v0.2.0 comparison. Regenerate the current SVG from the exact preserved inputs with:

```sh
python3 tools/descent_report.py docs/benchmarks/performance-data.json docs/benchmarks/releases/v0.2.0/results.json docs/benchmarks/performance.svg
```
