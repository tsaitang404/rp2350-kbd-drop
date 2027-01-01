# RP2350 KBD Drop

把文件拷进 U 盘，切换到键盘模式，按下 **BOOT**，RP2350 就会把文件名和内容依次输入到当前窗口。

这块板通过同一个 USB 接口提供两种功能。存储模式使用 FAT16，键盘模式使用标准 USB HID。接收端用纯文本编辑器就能看到输出。ASCII 文本直接输入，中文和二进制文件以 Base64 输出。

[选择固件](#选择固件) · [首次使用](#首次使用) · [输入示例](#输入示例) · [容量与迁移](#容量与迁移) · [从源码构建](#从源码构建) · [常见问题](#常见问题)

## 选择固件

预编译固件面向 **RP2350 + 16 MiB Flash，JEDEC ID 为 `EF 40 18`** 的板卡。两版均已通过实物存储测试。首次使用空白板卡可选 15 MiB 版，已有 3 MiB 卷且希望继续读写原文件时请选择 3 MiB 版。

| 固件 | FAT16 空盘可用空间 | 验证情况 |
| --- | ---: | --- |
| [3 MiB UF2](firmware/rp2350_kbd_drop-fat16-ef4018.uf2) | 约 2.97 MiB | 实物验证 USB 枚举、RESET 切换、8 KiB 文件写入与直接回读 |
| [15 MiB UF2](firmware/rp2350_kbd_drop-fat16-ef4018-15mib.uf2) | 约 14.87 MiB | [实物验证通过](#15-mib-版实物验证)，包括文件读写、末扇区读写和全盘顺序读取 |

点击上方文件后，在 GitHub 文件页选择 **Download raw file**。可用 [SHA256SUMS](firmware/SHA256SUMS) 校验下载文件。使用 4 MiB Flash 的开发板请按[构建配置](#从源码构建)自行编译。

> [!IMPORTANT]
> **已有 3 MiB 卷时，单刷 15 MiB 固件不会自动扩容。** 两版存储区重叠。扩容版识别到符合条件的旧卷时会以只读方式打开，方便复制文件。更换布局前请先阅读[容量与迁移](#容量与迁移)。

## 首次使用

### 1. 烧录固件

1. 确认板卡型号和 Flash 容量。板上有需要保留的数据时，先备份并核验。
2. 按住 **BOOT**（部分板卡标为 **BOOTSEL**）插入 USB，随后松开按键。
3. 将选好的 `.uf2` 文件复制到名为 `RP2350` 的启动盘。复制完成后设备会重启，通常显示为 `USB File Keyboard`。

### 2. 放入文件

短按一次 **RESET**。打开新出现的 `KBD-DROP` 盘，将要输入的文件放在**根目录**。第一次可以只放一个 `01.TXT`，内容写成 `Hello, RP2350!`。

在系统中**安全弹出** `KBD-DROP`，等写入完成后，再短按一次 **RESET** 切回键盘模式。

### 3. 开始输入

在目标电脑上打开空白的纯文本编辑器，把光标放到编辑区，切换到美式英文键盘布局并关闭 Caps Lock。短按 **BOOT**，等待输入结束。普通上电默认进入键盘模式，只有按下 BOOT 才会开始输入。

> [!TIP]
> `RP2350` 是刷写固件用的启动盘，`KBD-DROP` 是日常放文件的存储盘。看到前者时，松开 BOOT 并正常重新插入，再短按 RESET 即可切到存储模式。

## 输入示例

假设根目录中有两个 UTF-8 文件，均无 BOM，末尾无换行。

| 文件名 | 文件内容 |
| --- | --- |
| `01.TXT` | `Hello, RP2350!` |
| `02.TXT` | `你好` |

按下 BOOT 后，编辑器中会出现以下内容。

```text
01.TXT
Hello, RP2350!
02.TXT
5L2g5aW9
```

- 固件按文件名的字节顺序排列根目录中的普通文件。它跳过子目录、隐藏和系统文件。建议用 `01`、`02` 这样的前缀控制顺序。
- **文件名请使用可打印 ASCII 字符**。非 ASCII 文件名会中断这一批输入。文件内容可以包含任意字节。
- 固件优先检查 PNG、JPEG、ZIP、PDF 等已知二进制文件头。匹配时输出 Base64。其余文件若仅含可打印 ASCII、Tab、CR 或 LF，则直接输入，否则也输出 Base64。普通 Base64 文本可直接输入。
- 每个文件先输入文件名，再按一次 Enter，然后输入内容。相邻文件之间补足一次换行，CRLF 只产生一次 Enter。最后一个文件结束后不额外按 Enter。
- 如需还原原始字节，请在接收端单独解码对应的 Base64 内容。键盘会逐字符发送，建议先用小文件确认布局、焦点和接收效果。

## 容量与迁移

固件和配置保留 Flash 的前 1 MiB。下表给出相对于 Flash 起点的字节偏移，包含首尾地址。

| 板卡与布局 | 存储区 | 逻辑扇区数 | 每份 FAT 占用 |
| --- | --- | ---: | ---: |
| 4 MiB 板，3 MiB 卷 | `0x100000–0x3fffff` | 6,144 | 24 扇区 |
| EF4018，3 MiB 卷 | `0x400000–0x6fffff` | 6,144 | 24 扇区 |
| EF4018，15 MiB 卷 | `0x100000–0xffffff` | 30,720 | 120 扇区 |

每个扇区为 512 字节。15 MiB 卷扣除引导扇区、两份 FAT 和根目录后，文件数据区为 15,597,056 字节。

固件复用格式兼容的卷，只有选定区域全部为 `0xff` 时才自动创建 FAT16 文件系统。15 MiB 版还会在新卷首扇区仍为擦除状态时，检查 `0x400000` 处的旧版 EF4018 卷。匹配成功就只读提供原来的 3 MiB 卷。其他非空且无法识别的区域会受到保护，电脑可能显示无介质。

**从 3 MiB 升级到 15 MiB** 时，先把现有文件复制到电脑，另行备份并核验新卷将覆盖的整个区域。确认备份可用后，再单独准备与新布局一致的 15 MiB 文件系统并恢复文件。仓库中的 UF2 仅包含固件，板上没有独立的文件备份区。

### 15 MiB 版实物验证

在 EF4018 板上清空目标存储区并烧录 15 MiB 版后，Linux 先识别到 `USB File Keyboard`。短按 **RESET** 后，系统识别到可读写的 `KBD-DROP`，容量为 **15 MiB（15,728,640 字节）**。

| 实测项目 | 结果 |
| --- | --- |
| 文件读写 | 写入 8 KiB 临时文件，直接回读内容逐字节一致。删除文件后，两份 FAT 均恢复到测试前的状态。 |
| 末扇区读写 | 最后一个扇区（LBA 30719）写入与回读一致，测试后已还原，文件系统元数据未变。 |
| 全盘读取 | 顺序读完全部 30,720 个扇区，`fsck.fat -n` 复查无错误。 |

满盘写入和旧卷只读保护通过了[本机镜像测试](verify/test_volume.sh)。

## 从源码构建

需要带 TinyUSB 的 Raspberry Pi Pico SDK、`arm-none-eabi-gcc`、CMake、Ninja 和 Python 3。此项目使用 Pico SDK 2.3.1、picotool 2.3.1 和 ARM GCC 16.2.0 完成过构建。请先将 `PICO_SDK_PATH` 指向本机 SDK 目录。

以下示例构建 EF4018 的 15 MiB 版。不同配置建议使用独立构建目录。

```sh
cmake -S . -B build/ef4018-15m -G Ninja \
  -DPICO_BOARD=pico2 -DPICO_PLATFORM=rp2350 \
  -DKBD_FLASH_16M=ON -DKBD_VOLUME_MIB=15 \
  -DCMAKE_BUILD_TYPE=Release
cmake --build build/ef4018-15m --parallel
python3 -I verify/verify_uf2.py build/ef4018-15m/rp2350_kbd_drop.uf2
```

| 目标 | `KBD_FLASH_16M` | `KBD_VOLUME_MIB` |
| --- | --- | --- |
| 4 MiB 板，3 MiB 卷（默认） | `OFF` | `3` |
| EF4018，3 MiB 卷 | `ON` | `3` |
| EF4018，15 MiB 卷 | `ON` | `15` |

`pico2` 是本项目的基础板卡配置。移植到其他板卡时，请核对 QSPI Flash、BOOTSEL、RESET 的 RUN-low 信号和 LED 引脚。EF4018 版在写入模式记录或初始化卷之前会检查芯片 ID。ID 不匹配时会返回 BOOTSEL。

### 本机测试

以下命令可在 Linux 上从仓库根目录运行。C 测试使用主机 GCC，卷测试需要 `mtools` 和 `dosfstools`，HID 模拟测试需要配置好 `PICO_SDK_PATH`。卷测试只操作临时磁盘镜像。

```sh
(cd firmware && sha256sum -c SHA256SUMS)
python3 -I tests/test_file_rules.py
mkdir -p build/host
gcc -std=c11 -Wall -Wextra -Werror -Iinclude \
  tests/test_file_output.c src/file_output.c -o build/host/test_file_output
build/host/test_file_output
bash verify/test_volume.sh
bash verify/test_hid.sh
```

更多构建说明与实物测试记录见 [PC_BUILD_CONTEXT.md](PC_BUILD_CONTEXT.md)。文件分类、存储布局和键盘映射分别在 [file_output.c](src/file_output.c)、[flash_volume.c](src/flash_volume.c) 和 [keyboard.c](src/keyboard.c) 中实现。

## 常见问题

| 现象 | 优先检查 |
| --- | --- |
| 插入后只看到键盘 | 普通上电默认进入键盘模式。短按 RESET 切到存储模式。 |
| U 盘显示 0 B、无介质或提示格式化 | 先取消格式化，确认固件与 Flash 布局匹配，并检查旧数据是否触发非空保护。 |
| 刷了 15 MiB 版仍显示只读 3 MiB | 固件识别到旧卷。先备份原文件，再按迁移说明处理。 |
| 按 BOOT 没有输出或中途停止 | 检查根目录是否有普通文件、文件名是否全为 ASCII，以及编辑器是否一直处于焦点。 |
| 标点或大小写不对 | 使用美式英文键盘布局，关闭输入法转换和 Caps Lock。 |
