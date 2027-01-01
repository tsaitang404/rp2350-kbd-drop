#!/usr/bin/bash
# Simulate a blank flash in memory, then use mtools on a private disk image.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
src=$(realpath "${1:-$here/..}")
mkdir -p "$src/build"
work=$(mktemp -d "$src/build/volume.XXXXXXXX")
trap 'rm -r -- "$work"' EXIT
export TMPDIR="$work" LC_ALL=C
cd "$work"
for layout in 0:3 1:3 1:15; do
    flash=${layout%:*}
    mib=${layout#*:}
    printf "KBD_FLASH_16M=%s KBD_VOLUME_MIB=%s\n" "$flash" "$mib"
    gcc -std=c11 -Wall -Wextra -Werror -DKBD_FLASH_16M="$flash" -DKBD_VOLUME_MIB="$mib" \
        -DKBD_AUTO_SWITCH=1 -I"$here" -I"$src/include" \
        "$here/auto.c" "$src/src/auto_mode.c" -o check_auto
    ./check_auto
    gcc -std=c11 -Wall -Wextra -Werror -DKBD_FLASH_16M="$flash" -DKBD_VOLUME_MIB="$mib" \
        -I"$here" -I"$src/include" \
        "$here/check.c" "$src/src/flash_volume.c" -o check
    ./check vol.img
    fsck.fat -nv vol.img
    sizes=(0 1 511 512 513 2048 2049 6777 65537)
    if [[ $mib == 15 ]]; then
        ./check previous.img previous.bin
        cmp sample.bin previous.bin
        # Rehearse a file-level restore between two disposable images.
        mcopy -i vol.img previous.bin ::SAMPLE.BIN
        ./check vol.img restored.bin
        cmp sample.bin restored.bin
        fsck.fat -n vol.img
        echo 'Synthetic 3 MiB file restored to 15 MiB image and verified'
        sizes+=(3145729 15597056)
    fi
    for size in "${sizes[@]}"; do
        python3 -I - "$size" <<'PY'
import sys
from pathlib import Path
n=int(sys.argv[1])
Path("sample.bin").write_bytes((bytes(range(251))*(n//251+1))[:n])
PY
        mcopy -o -i vol.img sample.bin ::SAMPLE.BIN
        mcopy -o -i vol.img ::SAMPLE.BIN host.bin
        cmp sample.bin host.bin
        ./check vol.img from_fw.bin
        cmp sample.bin from_fw.bin
        printf '%s bytes passed\n' "$size"
    done
    fsck.fat -nv vol.img
    if [[ $layout == 1:3 ]]; then
        mv vol.img previous.img
    elif [[ $mib == 15 ]]; then
        printf x > extra.bin
        if mcopy -i vol.img extra.bin ::EXTRA.BIN 2>extra.err; then
            echo 'Unexpected free space on full volume' >&2
            exit 1
        fi
        grep -i 'disk full' extra.err
        ./check vol.img full.bin
        cmp sample.bin full.bin
        fsck.fat -n vol.img
    fi
done
