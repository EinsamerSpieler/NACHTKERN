#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# Run from any directory after building the requested graphics preset.
set -euo pipefail

if [[ $# -ne 1 || ! "$1" =~ ^linux-gpu-(debug|release|sanitize)$ ]]; then
    echo "Usage: bash tools/validate-vulkan.sh <graphics preset>" >&2
    exit 2
fi
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
cd "$root"
log_directory="${NK_VALIDATION_DIR:-$root/artifacts}"
mkdir -p "$log_directory"
settings="$log_directory/vk_layer_settings.txt"
log="$log_directory/vulkan-validation-$1.log"

# Use the project-local layer on hosts where the system package is absent.
local_layer="$root/.deps/validation/usr"
if [[ -f "$local_layer/lib/libVkLayer_khronos_validation.so" ]]; then
    export VK_ADD_LAYER_PATH="$local_layer/share/vulkan/explicit_layer.d"
    export LD_LIBRARY_PATH="$local_layer/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
fi
printf '%s\n' 'khronos_validation.validate_sync = true' \
              'khronos_validation.report_flags = error,warn,info' > "$settings"
export VK_LAYER_SETTINGS_PATH="$settings"
export VK_LOADER_LAYERS_ENABLE=VK_LAYER_KHRONOS_validation
export VK_LOADER_DEBUG=layer

if ! timeout 60s ctest --preset "$1" -V -R '^render_(capture|window)$|^reference_(capture|window|bench)$' > "$log" 2>&1; then
    tail -n 40 "$log" >&2
    exit 1
fi

# Triangle uses five Vulkan instances. Reference capture, window, and benchmark use five more.
if [[ $(grep -c 'Insert instance layer "VK_LAYER_KHRONOS_validation"' "$log") -ne 10 ||
      $(grep -c 'Inserted device layer "VK_LAYER_KHRONOS_validation"' "$log") -ne 10 ||
      $(grep -c 'CURRENT-VALIDATION-ENABLED' "$log") -ne 10 ||
      $(grep -c '  - Synchronization' "$log") -ne 10 ]]; then
    printf 'Could not verify core and synchronization validation for all ten instances. See %s\n' "$log" >&2
    exit 1
fi
if grep -E 'Validation (Error|Warning|Performance Warning)|VUID-|SYNC-HAZARD' "$log"; then
    printf 'Vulkan validation reported diagnostics. See %s\n' "$log" >&2
    exit 1
fi
printf 'Core and synchronization validation passed for ten Vulkan instances. Log: %s\n' "$log"
