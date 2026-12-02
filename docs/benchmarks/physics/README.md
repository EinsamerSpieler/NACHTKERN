# NACHTKERN Physics Measurements

## v0.2.0 Jolt fixed-step microbenchmark

`releases/v0.2.0/` records three fresh Release processes for each of 64, 256, and 1,024 falling dynamic bodies. Each run advanced 600 Jolt fixed ticks (10 seconds of simulated time at 60 Hz), plus one static floor body. The fixture was generated deterministically by `examples/physics/generate.py`. The command, fixture-generator digest, benchmark-runner digest, executable digest, source commit, host, per-run output, aggregate JSON and CSV are recorded in the archive.

| Dynamic bodies (+ static floor) | Median fixed-step time for 600 ticks | Range across three runs | Median time per tick | Median peak process RSS |
|---:|---:|---:|---:|---:|
| 64 (+1) | 27.248 ms | 27.065–28.197 ms | 0.0454 ms | 21.44 MiB |
| 256 (+1) | 61.059 ms | 60.547–61.634 ms | 0.1018 ms | 21.44 MiB |
| 1,024 (+1) | 254.421 ms | 252.692–255.253 ms | 0.4240 ms | 21.44 MiB |

These are headless simulation measurements. Time is the physics tool's reported fixed-step work, not the full game frame. Peak RSS is process high-water RSS from `wait4`, including process startup. This microbenchmark does not include rendering, asset loading, a player character, or a full interaction scene. It makes no cross-machine performance claim.

Recorded on CachyOS x86-64, AMD Ryzen 7 5800X, Release `nk-physics`, Jolt Physics 5.4.0. GPU and Vulkan driver are not applicable to this headless measurement. The main release notes report DESCENT rendering measurements separately.

Reproduce after building the Release physics tool with the pinned Jolt dependency:

```sh
python3 tools/physics_benchmark.py --output artifacts/physics/v020-repeat
```

The checked-in archive is checksum-manifested. Keep it separate from DESCENT datasets and preserve all previous measurement records.
