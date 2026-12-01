#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# Explicit setup step. Build and runtime use the verified local cache.
set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
cache="$root/.deps"
version=v1.81.0
commit=22c5385ad79d62893d2c49b8fa9b2c0f9112b1cc
sdk="filament-$version-linux.tgz"
source="filament-22c5385.tar.gz"
mkdir -p "$cache"
work=$(mktemp -d "$cache/.fetch-filament.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT

verify() {
    printf '%s  %s\n' "$2" "$1" | sha256sum --check
}

fetch() {
    local name=$1 url=$2 hash=$3
    if [[ -f "$cache/$name" ]] && verify "$cache/$name" "$hash"; then
        return
    fi
    curl --fail --location --retry 1 --max-time 180 --output "$work/$name" "$url"
    verify "$work/$name" "$hash"
    mv -f -- "$work/$name" "$cache/$name"
}

fetch "$sdk" "https://github.com/google/filament/releases/download/$version/$sdk" \
    ce4ee046c9ed7254448bca2a08fd25afce5481ec48d8c457391d19bfddda3a1f
fetch "$source" "https://codeload.github.com/google/filament/tar.gz/$commit" \
    b97db5f019d11853b1524f30663f2a5f744d4fd716c1df0b37df3207d2222392

mkdir -p "$cache/filament-$version" "$cache/filament-bluevk-$version"
tar -xzf "$cache/$sdk" --strip-components=1 -C "$cache/filament-$version"
tar -xzf "$cache/$source" --strip-components=3 -C "$cache/filament-bluevk-$version" \
    "filament-$commit/libs/bluevk/include"
printf 'Filament %s SDK and matching BlueVK headers are ready.\n' "$version"
mkdir -p "$cache/filament-import-$version"
tar -xzf "$cache/$source" --strip-components=3 -C "$cache/filament-import-$version" \
    "filament-$commit/third_party/cgltf/cgltf.h" "filament-$commit/third_party/stb/stb_image.h"
