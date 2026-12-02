#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
binary=${NK_BINARY:-"$root/build/gpu-debug/nk"}
if [[ ! -x "$binary" ]]; then
    echo "Build with cmake --preset linux-gpu-debug -DNK_PHYSICS=ON and cmake --build --preset linux-gpu-debug." >&2
    exit 2
fi
exec "$binary" scene play "$root/examples/pbr/workshop-physics.json" \
    --camera 71000000-0000-4000-8000-0000000000ff --controller physics "$@"
