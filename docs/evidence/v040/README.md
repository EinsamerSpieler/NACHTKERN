# Industrial Plant evidence

This is the separate NK-020 industrial-plant rendering benchmark. `results.json` contains 36 completed repeats at native 1920 × 1080, 2560 × 1440 and 3840 × 2160, four quality presets and three fixed camera stops per repeat. The two PNGs are actual Filament Vulkan framebuffer captures. The release host was CachyOS x86-64, Ryzen 7 5800X and Radeon RX 9070 GRE with RADV Mesa 26.3.1-arch3.5.

[Standalone SVG performance report](performance.svg) · [Data CSV](results.csv) · [Reproduction and protocol](../../../examples/tech-demo/README.md)

Each repeat sampled 360 serial frames plus an independent batched throughput run. GPU timestamps matched 354 of 360 frames in each repeat. Authored geometry totals 80 model instances and 6,012 triangles. Visible instance and draw-call counts, interactive throughput and end-to-end audio latency were unavailable. Physics and audio costs were separately measured in the 60-second fixed-tick replay. See PROGRESS.md. The archive includes the 108 individual JSON frame reports and a compressed replay trace. The capture manifest covers the full local set. Remaining full-resolution captures and console logs are retained locally under `artifacts/nk020/final`. No historical DESCENT data is used to infer a performance improvement or regression in this separate scene.

![Corridor Vulkan framebuffer](corridor-1920x1080.png)

![Machine room Vulkan framebuffer](machine-1920x1080.png)
