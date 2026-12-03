#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Derive small-prop 1K JPEG maps from licensed 2K Poly Haven originals."""
from pathlib import Path
import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1] / "examples/tech-demo/assets/pbr"
for stem in ("concrete", "floor", "steel", "rust"):
    for channel in ("base", "normal", "arm"):
        source = ROOT / f"{stem}_{channel}.jpg"
        target = ROOT / f"{stem}_{channel}_1k.jpg"
        with Image.open(source) as image:
            if image.size != (2048, 2048):
                raise SystemExit(f"unexpected source resolution: {source}: {image.size}")
            derived = image.resize((1024, 1024), Image.Resampling.LANCZOS)
            if channel == "normal":
                vectors = np.asarray(derived, dtype=np.float32) / 127.5 - 1.0
                vectors /= np.maximum(np.linalg.norm(vectors, axis=2, keepdims=True), 1e-8)
                derived = Image.fromarray(np.clip(np.rint((vectors + 1.0) * 127.5), 0, 255).astype(np.uint8), "RGB")
            derived.save(target, "JPEG", quality=95, subsampling=0, optimize=True)
