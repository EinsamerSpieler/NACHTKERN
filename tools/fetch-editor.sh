#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
source_archive="$root/.deps/filament-22c5385.tar.gz"
source_hash=b97db5f019d11853b1524f30663f2a5f744d4fd716c1df0b37df3207d2222392
revision=22c5385ad79d62893d2c49b8fa9b2c0f9112b1cc
destination="$root/.deps/editor-filament-v1.81.0"

if [[ ! -f "$source_archive" ]]; then
    bash "$root/tools/fetch-filament.sh"
fi
printf '%s  %s\n' "$source_hash" "$source_archive" | sha256sum --check
mkdir -p "$destination"
tar -xzf "$source_archive" --strip-components=1 -C "$destination" \
    "filament-$revision/libs/filagui" "filament-$revision/third_party/imgui"
