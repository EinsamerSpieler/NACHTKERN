#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
commit=036ea7b1d717b3e713ac9d8cbd47118fb9cd5d60
digest=4427d6ce190e049b186bb88dbfb8692c2373a7fc042c984b5f15396194aac958
mkdir -p .deps
stage=$(mktemp -d .deps/jolt-stage.XXXXXXXX)
trap 'rm -rf -- "$stage"' EXIT
curl -fLsS --max-time 120 "https://codeload.github.com/jrouwe/JoltPhysics/tar.gz/$commit" -o "$stage/source.tar.gz"
printf '%s  %s\n' "$digest" "$stage/source.tar.gz" | sha256sum -c
mkdir "$stage/tree"
tar xzf "$stage/source.tar.gz" -C "$stage/tree" --strip-components=1
printf '%s\n' "$commit" > "$stage/tree/.nk-source"
if [[ -e .deps/jolt ]]; then
    cmp "$stage/tree/.nk-source" .deps/jolt/.nk-source
else
    mv -T "$stage/tree" .deps/jolt
fi
