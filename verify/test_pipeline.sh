#!/usr/bin/bash
# Run the SDK MSC driver against simulated USB endpoints and NOR flash.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
src=$(realpath "${1:-$here/..}")
mkdir -p "$src/build"
work=$(mktemp -d "$src/build/pipeline.XXXXXXXX")
trap 'rm -r -- "$work"' EXIT
export TMPDIR="$work"
sed 's/OPT_OS_PICO/OPT_OS_NONE/' "$src/tusb_config.h" > "$work/tusb_config.h"
gcc -std=gnu11 -O2 -g -Wall -Wextra -Werror -Wno-unused-parameter \
    -DKBD_VOLUME_MIB=15 -DKBD_FLASH_16M=1 -I"$work" -I"$here" -I"$src/include" \
    -isystem "$PICO_SDK_PATH/lib/tinyusb/src" "$here/pipeline.c" "$here/flash_mock.c" \
    "$src/src/msc_pipeline.c" "$src/src/usb_descriptors.c" "$src/src/usb_storage.c" \
    "$src/src/flash_volume.c" -o "$work/test_pipeline"
"$work/test_pipeline"
