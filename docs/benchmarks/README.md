# NACHTKERN DESCENT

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

To regenerate the checked-in chart from the exact checked-in summary input, run:

```sh
python3 tools/descent_report.py docs/benchmarks/performance-data.json docs/benchmarks/performance.svg
```
