#!/usr/bin/bash
# Exercise the firmware's TinyUSB MSC callbacks with simulated NOR flash only.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
src=$(realpath "${1:-$here/..}")
mkdir -p "$src/build"
work=$(mktemp -d "$src/build/msc.XXXXXXXX")
trap 'rm -r -- "$work"' EXIT
export TMPDIR="$work"
for layout in 0:3 1:3 1:15; do
    printf "KBD_FLASH_16M=%s KBD_VOLUME_MIB=%s\n" "${layout%:*}" "${layout#*:}"
    gcc -std=c11 -O2 -Wall -Wextra -Werror -DKBD_FLASH_16M="${layout%:*}" \
        -DKBD_VOLUME_MIB="${layout#*:}" -I"$here" -I"$src/include" -I"$src" \
        -isystem "$PICO_SDK_PATH/lib/tinyusb/src" "$here/msc.c" "$here/flash_mock.c" \
        "$src/src/usb_storage.c" "$src/src/flash_volume.c" -o "$work/test_msc"
    "$work/test_msc"
done
