#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
binary=${NK_BINARY:-"$root/build/gpu-release/nk"}
fixture=${NK_TECH_DEMO_DIR:-"$root/artifacts/tech-demo"}
[[ -x "$binary" ]] || { printf 'Missing Release executable: %s\n' "$binary" >&2; exit 1; }
python3 "$root/examples/tech-demo/generate.py" "$fixture"
camera=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["start"])' "$fixture/cameras.json")
exec "$binary" scene play "$fixture/plant.json" --camera "$camera" --controller physics "$@"
