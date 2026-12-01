# NACHTKERN 0.0.2 test evidence

This directory preserves selected outputs from the CachyOS owner workstation's actual 0.0.2 gate on 2026-12-01. It contains test/validation logs with only the local checkout prefix redacted, actual framebuffer captures, their SHA-256 digests, and all three raw fixed-scene benchmark runs. No result in this directory is synthetic.

## Test outcomes

| Configuration | Result |
|---|---|
| Core Debug | 8/8 CTest cases passed |
| Core Release | 8/8 passed |
| Core ASan/UBSan | 8/8 passed |
| Vulkan Debug | 17/17 passed |
| Vulkan Release | 17/17 passed |
| Vulkan ASan/UBSan, RADV retained per process | 17/17 passed; LeakSanitizer remained active |
| Vulkan core/synchronization validation | Debug and Release: 10 Vulkan instances each, zero validation-layer errors or warnings |
| Default Vulkan ASan/UBSan, driver unload path | 10/17; seven Vulkan tests exposed the separately reproduced 128-byte RADV topology allocation on unload |

The paired sanitizer logs distinguish the default failing run, standalone reproduction, and process-local retained-driver passing run. This does not disable LeakSanitizer globally.

## Rendering captures

`entry.png`, `overview.png`, and `detail.png` are 960×640 Release Vulkan framebuffer readbacks from the three scene cameras. Their checksums are in `capture-sha256.txt`. They are visual evidence, not a claim of subjective owner acceptance.

## Benchmark protocol

`benchmark-1.json` through `benchmark-3.json` are the unmodified JSON results from the fixed Entry camera. Each run warmed up for 30 frames and then recorded 120 submitted frames at 960×640 with GPU completion awaited after each frame. The timing measures CPU wall time for submit plus wait; it excludes readback and PNG encoding. See the run summaries and limitations in [`PROGRESS.md`](../../../PROGRESS.md).

## Reproduction

The original unredacted, machine-local artifacts are excluded by `.gitignore`. The recorded exact reproduction scripts remain available in the private ignored `artifacts/v002/` workspace on the test machine; rebuild from the commands in `PROGRESS.md` to produce fresh logs locally.
