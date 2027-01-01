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
        "$here/check.c" "$here/flash_mock.c" "$src/src/flash_volume.c" "$src/src/typing_config.c" -o check
    ./check vol.img
    fsck.fat -nv vol.img
    # Test real FAT long names both with and without hidden attributes.
    cp vol.img config.img
    printf 'ordinary text' > visible.txt
    for name in CONFIG.INI .notes HIDDEN.TXT SYSTEM.TXT; do
        mcopy -i config.img visible.txt "::/$name"
    done
    mattrib -i config.img +h ::/HIDDEN.TXT
    mattrib -i config.img +s ::/SYSTEM.TXT
    ./check config.img result.txt 400 3000
    cmp result.txt visible.txt
    printf '\xef\xbb\xbf[Keyboard]\r\n Speed = 450 ; comment\r\nDelay=4500\r\n[other]\r\nSpeed=10' > cfg
    mcopy -i config.img cfg ::/.CoNfIg.InI
    ./check config.img result.txt 450 4500
    mattrib -i config.img +h ::/.CoNfIg.InI
    ./check config.img result.txt 450 4500
    mattrib -i config.img -h ::/.CoNfIg.InI
    printf '[Keyboard]\r\nBase64LineLength=76\r\nbase64linedelay = 35 ; ms\r\n[Other]\nBase64LineLength=4' > cfg
    mcopy -o -i config.img cfg ::/.CoNfIg.InI
    ./check config.img result.txt 400 3000 76 35
    printf 'Base64LineLength=0\nBase64LineDelay=0' > cfg
    mcopy -o -i config.img cfg ::/.CoNfIg.InI
    ./check config.img result.txt 400 3000 0 0
    printf 'Base64LineLength=4096\nBase64LineDelay=1000' > cfg
    mcopy -o -i config.img cfg ::/.CoNfIg.InI
    ./check config.img result.txt 400 3000 4096 1000
    printf 'Base64LineLength=255\nBase64LineDelay=1001' > cfg
    mcopy -o -i config.img cfg ::/.CoNfIg.InI
    ./check config.img result.txt 400 3000
    printf 'Base64LineLength=\nBase64LineDelay=' > cfg
    mcopy -o -i config.img cfg ::/.CoNfIg.InI
    ./check config.img result.txt 400 3000
    printf 'speed=501\nDelay=99999999999999999' > cfg
    mcopy -o -i config.img cfg ::/.CoNfIg.InI
    ./check config.img result.txt 400 3000
    printf '#%0505d\nspeed=250\n' 0 > cfg
    mcopy -o -i config.img cfg ::/.CoNfIg.InI
    ./check config.img result.txt 250 3000
    printf 'Speed=500\nDelay=1000' > cfg
    mcopy -o -i config.img cfg ::/.CoNfIg.InI
    ./check config.img result.txt 500 1000
    printf '[keyboard]\rSpeed=1\rDelay=60000' > cfg
    mcopy -o -i config.img cfg ::/.CoNfIg.InI
    ./check config.img result.txt 1 60000
    printf 'Speed=0\nDelay=4500' > cfg
    mcopy -o -i config.img cfg ::/.CoNfIg.InI
    ./check config.img result.txt 400 4500
    printf 'Speed=275\nDelay=999' > cfg
    mcopy -o -i config.img cfg ::/.CoNfIg.InI
    ./check config.img result.txt 275 3000
    printf 'Speed=50\0Delay=1000' > cfg
    mcopy -o -i config.img cfg ::/.CoNfIg.InI
    ./check config.img result.txt 400 3000
    printf 'Speed=50\n#%04096d' 0 > cfg
    mcopy -o -i config.img cfg ::/.CoNfIg.InI
    ./check config.img result.txt 400 3000
    cmp result.txt visible.txt
    echo 'Hidden files, .config.ini values and fallback passed'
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
