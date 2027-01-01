#!/usr/bin/bash
set -eu -o pipefail
here=$(cd "$(dirname "$0")" && pwd)
src=$(realpath "${1:-$here/..}")
mkdir -p "$src/build"
work=$(mktemp -d "$src/build/hid.XXXXXXXX")
trap 'rm -r -- "$work"' EXIT
export TMPDIR="$work"
gcc -std=c11 -Wall -Wextra -Werror -I"$here/hid" -I"$src/include" -I"$src" \
    -isystem "$PICO_SDK_PATH/lib/tinyusb/src" "$here/hid/test.c" \
    "$src/src/keyboard.c" -o "$work/test_hid"
"$work/test_hid"
