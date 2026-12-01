#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
mkdir -p .deps/world
cd .deps/world
temporary=$(mktemp -d .fetch.XXXXXXXX)
trap 'rm -rf -- "$temporary"' EXIT
fetch() {
    local name=$1 url=$2 hash=$3
    if ! [[ -f "$name.tar.gz" ]] || ! printf '%s  %s\n' "$hash" "$name.tar.gz" | sha256sum -c; then
        curl -fL --retry 1 --max-time 60 "$url" -o "$temporary/$name.tar.gz"
        printf '%s  %s\n' "$hash" "$temporary/$name.tar.gz" | sha256sum -c
        mv -f "$temporary/$name.tar.gz" "$name.tar.gz"
    fi
    mkdir -p "$name"
    tar -xzf "$name.tar.gz" -C "$name" --strip-components=1
}
fetch entt-3.15.0 https://codeload.github.com/skypjack/entt/tar.gz/refs/tags/v3.15.0 01466fcbf77618a79b62891510c0bbf25ac2804af5751c84982b413852234d66
fetch json-3.12.0 https://codeload.github.com/nlohmann/json/tar.gz/refs/tags/v3.12.0 4b92eb0c06d10683f7447ce9406cb97cd4b453be18d7279320f7b2f025c10187
