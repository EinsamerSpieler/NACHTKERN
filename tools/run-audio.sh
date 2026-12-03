#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
binary=${NK_BINARY:-"$root/build/gpu-release/nk"}
fixture="$root/artifacts/audio-workshop"
python3 "$root/examples/audio/workshop.py" "$fixture"
exec "$binary" scene play "$fixture/workshop-audio.json" \
    --camera 71000000-0000-4000-8000-0000000000ff --controller physics "$@"
