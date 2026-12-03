#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
export PATH="$root/.deps/cmake/cmake/data/bin:$root/.deps/ninja/usr/bin:$PATH"
binary=${NK_EDITOR_BINARY:-"$root/build/gpu-release/nk-editor"}
cd "$root"
if [[ -z ${NK_EDITOR_BINARY:-} ]]; then
    cmake --build --preset linux-gpu-release --target nk-editor
fi
if [[ ! -x "$binary" ]]; then
    printf 'Missing editor executable %s. Build with NK_GRAPHICS=ON and NK_EDITOR=ON.\n' "$binary" >&2
    exit 1
fi
mkdir -p artifacts/editor
export NK_EDITOR_LAYOUT=${NK_EDITOR_LAYOUT:-"$root/artifacts/editor/layout.txt"}
fixture=${NK_TECH_DEMO_DIR:-"$root/artifacts/tech-demo"}
export NK_TECH_DEMO_SCENE="$fixture/plant.json"
if [[ ${1:-} == --tech-demo ]]; then
    shift
    python3 examples/tech-demo/generate.py "$fixture"
    set -- "$fixture/plant.json" "$@"
elif [[ ! -f "$NK_TECH_DEMO_SCENE" ]]; then
    python3 examples/tech-demo/generate.py "$fixture"
fi
exec "$binary" "$@"
