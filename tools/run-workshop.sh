#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
set -euo pipefail

root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
binary="${NK_BINARY:-$root/build/gpu-release/nk}"
scene="$root/examples/pbr/workshop-lighting.json"
camera="71000000-0000-4000-8000-0000000000ff"

if [[ ! -x "$binary" ]]; then
  printf 'NACHTKERN graphics executable not found: %s\nBuild it with: cmake --preset linux-gpu-release && cmake --build --preset linux-gpu-release\n' "$binary" >&2
  exit 2
fi
if [[ "$($binary --version)" != "0.2.0" ]]; then
  printf 'Expected NACHTKERN 0.2.0 at %s; got %s\n' "$binary" "$($binary --version)" >&2
  exit 2
fi
exec "$binary" scene play "$scene" --camera "$camera" "$@"
