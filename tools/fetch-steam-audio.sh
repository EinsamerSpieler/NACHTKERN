#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
mkdir -p .deps
stage=$(mktemp -d .deps/steamaudio-stage.XXXXXX)
trap 'rm -rf -- "$stage"' EXIT
curl -fsSL --max-time 180 https://github.com/ValveSoftware/steam-audio/releases/download/v4.8.1/steamaudio_4.8.1.zip -o "$stage/sdk.zip"
printf '%s  %s\n' 4a0aa5ec1176f38f0b0993a37c2259d9e86f27e22d5e24f83ec4c3cb9a1d5449 "$stage/sdk.zip" | sha256sum -c -
unzip -oq "$stage/sdk.zip" steamaudio/include/phonon.h steamaudio/include/phonon_version.h steamaudio/lib/linux-x64/libphonon.so -d .deps
