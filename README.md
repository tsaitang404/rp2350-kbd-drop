# RP2350 keyboard file drop

This is the first firmware implementation of the design discussed in the
conversation:

- normal boot enumerates as a USB HID keyboard;
- BOOTSEL starts a batch output of every ordinary file in the flash volume;
- RESET toggles between keyboard and USB Mass Storage modes;
- storage mode exposes a FAT16 volume backed by the remaining flash;
- recognised binary file headers are Base64 encoded without scanning the rest;
- otherwise, keyboard-safe ASCII (including an already Base64-encoded text file)
  is sent unchanged and other files are streamed as Base64;
- one Enter is used between adjacent files.

The project expects the official Raspberry Pi Pico SDK through `PICO_SDK_PATH`.
The default CMake board is `pico2`; override `PICO_BOARD` for the actual RP2350
board. The flash layout assumes 4 MiB and reserves the first MiB for firmware.

## Build

```sh
export PICO_SDK_PATH=/path/to/pico-sdk
cmake -S . -B build -DPICO_BOARD=pico2 -DPICO_PLATFORM=rp2350
cmake --build build -j
```

The generated UF2 is `build/rp2350_kbd_drop.uf2`.

### EF4018 flash (16 MiB), 15 MiB FAT16 disk

The [15 MiB UF2](firmware/rp2350_kbd_drop-fat16-ef4018-15mib.uf2) reserves
the first MiB for firmware and configuration. Its disk spans flash offsets
`0x100000` through `0xffffff`. The 30,720 logical sectors contain 30,463
data clusters of 512 bytes each (15,597,056 bytes available on an empty disk).

```sh
cmake -S . -B build/15m/rp2350 -G Ninja -DPICO_BOARD=pico2 -DPICO_PLATFORM=rp2350 -DKBD_FLASH_16M=ON -DKBD_VOLUME_MIB=15 -DCMAKE_BUILD_TYPE=Release
cmake --build build/15m/rp2350 --parallel
python3 -I verify/verify_uf2.py build/15m/rp2350/rp2350_kbd_drop.uf2
bash verify/test_volume.sh
```

**Plan migration before flashing an occupied board.** The UF2 contains only
firmware. It reuses a compatible 15 MiB volume or initializes a fully erased
15 MiB range. If the new boot sector is erased and the previous EF4018
3 MiB disk is recognized at `0x400000`, the old disk remains readable and
write-protected. Other unrecognized nonempty regions remain untouched.
Expansion of an occupied board requires a separate backup, preparation of
the larger filesystem and restoration of the files. The two layouts overlap.

### EF4018 flash (16 MiB), original 3 MiB disk

The [original 3 MiB UF2](firmware/rp2350_kbd_drop-fat16-ef4018.uf2) is
preserved. To build the current source for this layout, use the following profile.
It requires Pico SDK 2.3.1 or a compatible SDK with `pico_override_flash_size`.

```sh
cmake -S . -B build/ef4018 -G Ninja -DPICO_BOARD=pico2 -DPICO_PLATFORM=rp2350 -DKBD_FLASH_16M=ON -DKBD_VOLUME_MIB=3 -DCMAKE_BUILD_TYPE=Release
cmake --build build/ef4018 --parallel
python3 -I verify/verify_uf2.py build/ef4018/rp2350_kbd_drop.uf2
```

The profile checks for JEDEC ID `EF 40 18` before writing the mode record or
initializing the volume. A mismatch returns the device to BOOTSEL. The mode
record stays at flash offset `0x0ff000`. The 3 MiB FAT16 volume uses offsets
`0x400000` through `0x6fffff`. The old `0x100000` through `0x3fffff` window
is left intact. Files are not migrated between these two windows. Use the same
profile for later updates to keep seeing the same volume.

An existing compatible volume is reused. Only a fully erased volume is
automatically initialized. An incompatible, nonempty region remains protected
and can appear as a drive with no medium. Back up the region before any
attempt to reformat it.

## Important board-specific items

1. Set the correct `PICO_BOARD` and LED pin for the actual RP2350 board.
2. Confirm the board has 4 MiB flash before using the default layout.
3. Confirm that the board's RESET button produces the RP2350 RUN-low reset
   indication. The firmware uses that indication to toggle modes.
4. The keyboard mapping is the standard US HID layout. Non-ASCII filenames
   cannot be entered reliably by a generic HID keyboard and currently produce
   an error indication.

The firmware deliberately has no payload backup area. An interrupted host write
can leave the FAT volume inconsistent; safely eject the storage volume before
pressing RESET.

UTF-8 containing only ASCII characters is sent directly. UTF-8 containing
non-ASCII bytes is Base64 encoded because a generic USB HID keyboard cannot
reliably emit arbitrary Unicode characters.
