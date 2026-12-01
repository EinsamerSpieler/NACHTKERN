#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# Read-only Linux inventory. Run from project root; output stays local.
set -u
mkdir -p artifacts
{
  printf '=== OS ===\n'; grep -E '^(NAME|VERSION_ID)=' /etc/os-release 2>/dev/null || true
  uname -srmo
  printf '=== CPU / RAM ===\n'; lscpu | grep -E '^(Architecture|CPU\(s\)|Model name):' || true
  free -h
  printf '=== Tools ===\n'
  for tool in cmake ninja c++ git; do
    if command -v "$tool" >/dev/null; then "$tool" --version | head -n 1; else printf '%s: missing\n' "$tool"; fi
  done
  printf '=== Session ===\nXDG_SESSION_TYPE=%s\n' "${XDG_SESSION_TYPE:-unset}"
  printf '=== GPU ===\n'
  if command -v lspci >/dev/null; then lspci -nnk | grep -EA3 'VGA compatible controller|3D controller|Display controller' || true; else echo 'lspci unavailable'; fi
  if [[ -d /dev/dri ]]; then ls /dev/dri; else echo '/dev/dri absent'; fi
  printf '=== Vulkan ===\n'
  if command -v vulkaninfo >/dev/null; then timeout 20s vulkaninfo --summary; printf 'vulkaninfo exit=%s\n' "$?"; else echo 'vulkaninfo unavailable'; fi
} > artifacts/doctor-initial.log 2>&1
cat artifacts/doctor-initial.log
