#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
binary=${NK_EDITOR_BINARY:-"$root/build/gpu-release/nk-editor"}
if [[ ! -x "$binary" ]]; then
    printf 'Missing %s. Build with NK_GRAPHICS=ON and NK_EDITOR=ON.\n' "$binary" >&2
    exit 1
fi
cd "$root"
mkdir -p artifacts/editor
export NK_EDITOR_LAYOUT=${NK_EDITOR_LAYOUT:-"$root/artifacts/editor/layout.txt"}
if [[ ${1:-} == --tech-demo ]]; then
    shift
    fixture=${NK_TECH_DEMO_DIR:-"$root/artifacts/tech-demo"}
    python3 examples/tech-demo/generate.py "$fixture"
    set -- "$fixture/plant.json" "$@"
fi
exec "$binary" "$@"
