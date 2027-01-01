# RP2350 USB 文件键盘：PC 试编译上下文

版本：prototype v0.1

工程支持原设计的 4 MiB Flash 板和本次实测的 16 MiB EF4018 板。设备在键盘模式下模拟 USB HID 键盘，在存储模式下模拟 USB Mass Storage。

## 设备行为

| 操作 | 行为 |
|---|---|
| 插入设备 | 默认进入键盘模式 |
| 按 BOOT | 按文件名排序，依次输出存储区中的所有普通文件 |
| 按 RESET | 键盘模式和存储模式之间切换 |
| 插入时按住 BOOT | 由 RP2350 ROM 进入官方 UF2 刷写模式 |

键盘输出形式为：

```text
文件名 + Enter
文件内容
文件间 Enter
```

设备不负责目标电脑上的文件还原或 Base64 解码。

## 文件处理规则

存储模式显示一个 FAT16 文件系统。根目录可以放多个普通文件，不固定文件名、不限制扩展名。

每个文件的判断顺序：

1. 如果文件头命中已知二进制格式（PNG、JPEG、GIF、ZIP、GZIP、7z、ELF、PDF、PE、RAR 等），直接将原文件流式转换成标准 Base64。
2. 未命中二进制文件头时，如果整个文件都是可输入 ASCII（可打印 ASCII、Tab、CR、LF），原样模拟键盘输入。
3. 其他文件转成 Base64 后输入。

因此，已经是 Base64 的文本文件会被当作 ASCII 原样输入，不会二次编码。含中文或其他非 ASCII 字节的 UTF-8 文件会转成 Base64。

文件之间默认保证至少有一个 Enter；如果前一个 ASCII 文件本身已经以换行结束，不再重复增加空行。最后一个文件后不额外增加 Enter。

## Flash 分区

实测板的 JEDEC ID 为 `EF 40 18`，SFDP 报告 16,777,216 字节。它最初的存储区没有有效的 FAT16 引导扇区，且有 128 个扇区并非擦除状态，触发了非空保护。此板使用 `-DKBD_FLASH_16M=ON`，用 `KBD_VOLUME_MIB` 另选磁盘容量。

| 区域 | 地址/大小 |
|---|---:|
| 固件和配置 | `0x000000` 起，预留到 `0x100000` |
| RESET 模式记录 | 所有配置均在 `0x0ff000`，占 4 KiB |
| 原 4 MiB 板的存储区 | 默认配置使用 `0x100000–0x3fffff`，共 3 MiB |
| EF4018 原版 3 MiB 卷 | `KBD_VOLUME_MIB=3` 使用 `0x400000–0x6fffff`，保留最初的存储区 |
| EF4018 扩容 15 MiB 卷 | `KBD_VOLUME_MIB=15` 使用 `0x100000–0xffffff`，包含以上两个存储区 |

EF4018 版会在写入模式记录和初始化磁盘前核对芯片型号。不匹配时直接返回 BOOTSEL。选定区域全为 `0xff` 时才会自动创建文件系统。已有兼容卷直接复用。

## 15 MiB 版实物验证

[扩容版 UF2](firmware/rp2350_kbd_drop-fat16-ef4018-15mib.uf2) 只包含固件。磁盘共 30,720 个 512 字节扇区。保留 1 个引导扇区，两份 FAT 各占 120 个扇区，根目录占 16 个扇区。文件数据从扇区 257 开始，空盘可用 15,597,056 字节，约 14.87 MiB。

在 EF4018 板上清空目标存储区并烧录后，短按 RESET 可从键盘模式切换到 15 MiB FAT16 存储模式。8 KiB 文件和末扇区（LBA 30719）写入后均直接回读，比对一致。删除临时文件、还原末扇区后，顺序读取全部 30,720 个扇区，`fsck.fat -n` 检查通过。满盘写入和旧卷只读保护另用合成镜像验证。

**单刷 UF2 不会迁移现有文件。** 若新卷首扇区仍为擦除状态且能识别原 EF4018 的 3 MiB 卷，固件会只读提供旧卷。其余非空且格式不兼容的区域会保留数据并报告无介质。实际扩容前需要备份并核验整个重叠区域，再准备 15 MiB 文件系统并恢复文件。

## 3 MiB 版实物验证

[已烧录的 EF4018 版 UF2](firmware/rp2350_kbd_drop-fat16-ef4018.uf2) 在启动时枚举为键盘，短按 RESET 后枚举为 `KBD-DROP`。系统识别到 6,144 个 512 字节扇区，合计 3,145,728 字节。FAT16 数据区有 6,079 个簇，共 3,112,448 字节。

已验证 8 KiB 临时文件写入和直接回读，删除测试文件后，两份 FAT、原有有效目录项和已分配簇的内容与测试前一致。最后一次 `fsck.fat -n` 无错误。切换模式前请先安全弹出磁盘。

没有 payload 备用区。正常掉电不会自动清空文件，但正在写 Flash 时断电可能损坏 FAT 或当前文件。修改文件后请在电脑上安全弹出，再按 RESET。

## PC 编译环境

需要：

- Raspberry Pi Pico SDK
- ARM GNU Toolchain，包含 `arm-none-eabi-gcc`
- CMake
- Ninja 或 GNU Make

EF4018 的 15 MiB 版使用以下命令。要保留原有 3 MiB 布局，请改用 `-DKBD_VOLUME_MIB=3` 和独立的构建目录。原 4 MiB 板只能构建 3 MiB 卷，并且需要去掉 `-DKBD_FLASH_16M=ON`。

Linux/macOS

```sh
export PICO_SDK_PATH=/path/to/pico-sdk
cmake -S . -B build/15m/rp2350 -DPICO_BOARD=pico2 -DPICO_PLATFORM=rp2350 -DKBD_FLASH_16M=ON -DKBD_VOLUME_MIB=15 -DCMAKE_BUILD_TYPE=Release
cmake --build build/15m/rp2350 -j
```

Windows PowerShell：

```powershell
$env:PICO_SDK_PATH = "C:\path\to\pico-sdk"
cmake -S . -B build/15m/rp2350 -DPICO_BOARD=pico2 -DPICO_PLATFORM=rp2350 -DKBD_FLASH_16M=ON -DKBD_VOLUME_MIB=15
cmake --build build/15m/rp2350 --config Release
```

生成的 UF2 通常位于：

```text
build/15m/rp2350/rp2350_kbd_drop.uf2
```

当前 CMake 默认使用 `pico2` 作为 RP2350 板卡配置。你的实际公头板如果有专用 Pico SDK board 定义，应替换 `PICO_BOARD`；如果没有，先用 `pico2` 编译，再根据实物修改 LED 引脚和板卡初始化配置。

## PC 侧测试

不需要 Pico 硬件即可运行核心输出规则测试：

```sh
mkdir -p build/host
python3 tests/test_file_rules.py
gcc -std=c11 -Wall -Wextra -Werror \
    -Iinclude tests/test_file_output.c src/file_output.c \
    -o build/host/test_file_output
build/host/test_file_output
bash verify/test_volume.sh
bash verify/test_hid.sh
```

测试覆盖 ASCII、已经是 Base64 的文本、PNG 二进制和 UTF-8 中文文件。卷测试使用 mtools 和 dosfstools 在临时镜像上验证三种布局、旧卷只读保护和 15 MiB 满盘读写。HID 测试需要带 TinyUSB 的 Pico SDK。

## 当前原型限制

- RESET 模式切换依赖 RP2350 `RUN-low` 复位标志。其他板卡需要确认 RESET 线路行为。
- 键盘字符映射使用标准 US HID 键盘布局。
- 文件名按键盘直接输入；非 ASCII 文件名无法通过通用 HID 键盘可靠输入。
- USB VID/PID 使用原型值，正式公开发布前应替换为合法的 VID/PID。
