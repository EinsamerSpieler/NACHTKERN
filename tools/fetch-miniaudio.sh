#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
mkdir -p .deps
stage=$(mktemp -d .deps/miniaudio-stage.XXXXXX)
trap 'rm -rf -- "$stage"' EXIT
curl -fsSL --max-time 120 https://codeload.github.com/mackron/miniaudio/tar.gz/refs/tags/0.11.23 -o "$stage/source.tar.gz"
printf '%s  %s\n' 1062155cc5882b55c48cb37f57a4dc783669e83ae0838535c62b206eeb1587a6 "$stage/source.tar.gz" | sha256sum -c -
tar -xzf "$stage/source.tar.gz" --strip-components=1 -C "$stage" miniaudio-0.11.23/miniaudio.h miniaudio-0.11.23/LICENSE
mkdir -p .deps/miniaudio
mv -- "$stage/miniaudio.h" "$stage/LICENSE" .deps/miniaudio/
