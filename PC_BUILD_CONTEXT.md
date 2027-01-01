# RP2350 USB 文件键盘构建与实测记录

工程支持原设计的 4 MiB Flash 板和本次实测的 16 MiB EF4018 板。设备在键盘模式下模拟 USB HID 键盘，在存储模式下模拟 USB Mass Storage。

## 设备行为

默认构建和 v0.1.0 固件使用按键操作。仓库另提供 [GPIO22 插拔自动版](README.md#插拔自动版)。两种固件共用 FAT16 布局，使用不同的模式记录格式。

| 操作 | 按键版 | 插拔自动版 |
| --- | --- | --- |
| 断电后插入 | 进入键盘模式 | 首次进入存储，之后存储和键盘交替 |
| 开始输入 | 键盘模式下短按 BOOT | 键盘连续就绪后默认等待 3 秒，输入一次 |
| 短按 RESET | 在两种模式之间切换 | 回到存储模式 |
| 按住 BOOT 插入 | 进入 RP2350 启动盘 | 进入 RP2350 启动盘 |

从当前源码构建时，每个文件的键盘输出格式如下。

```text
文件名 + Enter
原文件 SHA-256（64 位小写十六进制）+ Enter
文件内容
文件间 Enter
```

v0.4.0 和更早的 Release 固件没有哈希行。当前源码使用 Pico SDK 的 `pico_sha256`，按文件读取时将原始字节送给 RP2350 的 SHA-256 硬件。读完并确认字节数与目录项一致后才输出文件名和哈希。空文件也有哈希。读取失败时停止发送，避免输出部分文件的摘要。

## 文件处理规则

存储模式显示一个 FAT16 文件系统。根目录可以放多个普通文件，不固定文件名、不限制扩展名。调速版在列出待输入文件时跳过子目录、以点开头的文件及带 FAT 隐藏或系统属性的文件。进入键盘模式时，固件会单独读取根目录的 [`.config.ini`](README.md#输入速度与等待时间)。

每个文件的判断顺序：

1. 如果文件头命中已知二进制格式（PNG、JPEG、GIF、ZIP、GZIP、7z、ELF、PDF、PE、RAR 等），直接将原文件流式转换成标准 Base64。
2. 未命中二进制文件头时，如果整个文件都是可输入 ASCII（可打印 ASCII、Tab、CR、LF），原样模拟键盘输入。
3. 其他文件转成 Base64 后输入。

因此，已经是 Base64 的文本文件会被当作 ASCII 原样输入，不会二次编码。含中文或其他非 ASCII 字节的 UTF-8 文件会转成 Base64。

文件之间默认保证至少有一个 Enter。如果前一个 ASCII 文件本身已经以换行结束，不再重复增加空行。最后一个文件后不额外增加 Enter。

### Base64 分行测试

当前源码仅对固件生成的 Base64 [分行并停顿](README.md#base64-分行与停顿)。编码器跨 512 字节读块保留余数和列号，每个文件单独计数。达到行宽后，等下一组四个字符准备好才发送 Enter，末组含 `=` 时也按同一规则处理。按键释放后继续处理 USB 和灯效，等待结束后按原速输入。断开 USB 时停止发送。

主机模拟测试使用 312,254 字节的 HTML 文件，经过 C 编码器和模拟 HID 按键还原出 416,340 个 Base64 字符。默认每行 256 个字符，共 1,627 行。在每秒 400 个字符、每次换行额外等待 20 毫秒的模拟时钟下，1,626 次换行和停顿共增加约 36.6 秒。

加入哈希行前，将模拟输出离线回放到无插件、无自动缩进的 Vim 插入模式，删除文件名行后保存。GNU `base64 -d` 直接解码保存的 LF 文本，结果与原文件逐字节一致。另测 CRLF 文本，移除回车和换行后解码也一致。这些测试未覆盖实板 USB 输入和终端实时处理。

### SHA-256 与 Base64 分行实板验证

在 16 MiB EF4018 直插板上烧录 [15 MiB GPIO22 插拔自动校验版 UF2（74,240 字节）](firmware/rp2350_kbd_drop-fat16-ef4018-15mib-auto-rgb-gp22-speed400-pipeline-sha256.uf2)，启用双缓冲。UF2 与[配套 BIN（36,780 字节）](firmware/rp2350_kbd_drop-fat16-ef4018-15mib-auto-rgb-gp22-speed400-pipeline-sha256.bin) 逐页一致。两份文件的摘要见 [SHA256SUMS](firmware/SHA256SUMS)。

测试用 Linux 的 VTE 终端运行 Vim 9.2，关闭插件和自动缩进，保持插入模式。速度为每秒 400 个字符，Base64 每行 256 个字符，换行后额外等待 20 毫秒。

本次传输一个 312,254 字节的 HTML 文件，约 18 分钟收完。第一行文件名与原件一致，第二行的 64 个小写十六进制字符与原文件 SHA-256 一致。正文共 1,627 行，末行 84 个字符。移除换行后，416,340 个 Base64 字符与本机编码结果逐个相同。

使用 [校验脚本](verify/verify_base64.py) 严格解码，并用 GNU `base64 --decode` 独立复核。两次解码结果均与原文件逐字节一致。该结果来自上述设备和编辑器的一轮完整传输，其他接收环境仍应逐次核对哈希。

## Flash 分区

实测板的 JEDEC ID 为 `EF 40 18`，SFDP 报告 16,777,216 字节。它最初的存储区没有有效的 FAT16 引导扇区，且有 128 个扇区并非擦除状态，触发了非空保护。此板使用 `-DKBD_FLASH_16M=ON`，用 `KBD_VOLUME_MIB` 另选磁盘容量。

| 区域 | 地址/大小 |
|---|---:|
| 固件和配置 | `0x000000` 起，预留到 `0x100000` |
| 模式记录 | 位于 `0x0ff000`，占 4 KiB。自动版每次完成模式切换并就绪后写一页，写满 16 页后回收 |
| 原 4 MiB 板的存储区 | 默认配置使用 `0x100000–0x3fffff`，共 3 MiB |
| EF4018 原版 3 MiB 卷 | `KBD_VOLUME_MIB=3` 使用 `0x400000–0x6fffff`，保留最初的存储区 |
| EF4018 扩容 15 MiB 卷 | `KBD_VOLUME_MIB=15` 使用 `0x100000–0xffffff`，包含以上两个存储区 |

EF4018 版会在写入模式记录和初始化磁盘前核对芯片型号。不匹配时直接返回 BOOTSEL。选定区域全为 `0xff` 时才会自动创建文件系统。已有兼容卷直接复用。

## 存储写入优化

v0.3.0 每次处理一个 512 字节逻辑扇区。连续覆盖一个对齐的 4 KiB 块时，如果 8 个扇区都变化，同一块会擦除 8 次。当前源码将 [TinyUSB MSC 缓冲区](tusb_config.h) 增至 4 KiB，逻辑扇区仍为 512 字节，USB 批量传输的包长仍为 64 字节。使用相同存储布局升级时无需重新格式化。

[写入逻辑](src/flash_volume.c)按物理块拆分每次回调的数据。同一块内的改动合并处理，内容相同则跳过。变化的 256 字节页原先全为 `0xff` 时可直接编程。需要擦除时，固件保留同块内的其他数据，擦除一次后只写回非空页。如果主机每次只发一个扇区，或写入跨越物理块边界，覆盖写入的收益会较小。

[双缓冲版](src/msc_pipeline.c)在同一条 `WRITE(10)` 命令内使用两个 4 KiB 缓冲区。固件把当前块留在独立的 SRAM 缓冲区，让 USB 接收下一块，再写入并校验当前块。对齐的整块直接从 SRAM 编程，部分覆盖才需要合并原数据。最后一块同步完成，即使长度恰好为 4 KiB 也要先回读再报告成功。中途写入失败时会丢弃已经接收的下一块，并向主机报告失败。

RP2350 Arm 版默认启用 `KBD_MSC_PIPELINE`。使用 Pico SDK 2.3.1 配套的 TinyUSB（`86ad6e56`）时，应用代码和 USB 中断处理程序在 SRAM 运行。CMake 会核对 MSC 驱动文件，遇到其他版本时提示并回退到同步写入。也可以在配置时指定 `-DKBD_MSC_PIPELINE=OFF` 使用同步版。两者的卷布局和切换记录兼容。

[USB 存储接口](src/usb_storage.c)在向主机报告成功前回读并核对每个改动过的完整物理块。擦写过程中断电仍可能损坏同块的数据，电脑也可能缓存写入，拔出前请安全弹出。

### 双缓冲版写入实测

实测使用 [15 MiB GPIO22 双缓冲版 UF2（72,192 字节）](firmware/rp2350_kbd_drop-fat16-ef4018-15mib-auto-rgb-gp22-speed400-pipeline.uf2)。[配套 BIN（35,800 字节）](firmware/rp2350_kbd_drop-fat16-ef4018-15mib-auto-rgb-gp22-speed400-pipeline.bin) 用于核对 UF2 内容。两份文件的摘要均收录在 [SHA256SUMS](firmware/SHA256SUMS) 中。烧录前后直接读取引导扇区、两份 FAT、根目录和原有文件，内容一致。

在同一块 EF4018 板和同一 Linux USB 口上，用 `mcopy` 向未挂载的 FAT16 卷复制临时文件。计时包含文件系统元数据写入、`fsync` 和 `SYNCHRONIZE CACHE(10)`，回读校验另计。对照组取 v0.3.0 之后开发的 4 KiB 同步写入版的一次实测记录，双缓冲版取三轮中位数。两版均为本机构建。

| 场景 | 同步版 KiB/s | 双缓冲版 KiB/s | 双缓冲版耗时 |
| --- | ---: | ---: | ---: |
| 32 KiB 写入空白区域 | 138.48 | 162.07 | 0.197 秒 |
| 32 KiB 复用已写区域 | 71.73 | 101.57 | 0.315 秒 |
| 312,254 字节 HTML 文件写入空白区域 | 246.64 | 318.66 | 0.957 秒 |
| 1 MiB 写入空白区域 | 208.28 | 261.84 | 3.911 秒 |
| 1 MiB 原位置覆盖 | 108.77 | 120.32 | 8.510 秒 |

三轮测试均在写入前确认空白区域为 `0xff`，1 MiB 覆盖写入使用与新建时相同的扇区和不同的内容。每次都通过文件系统读回和 `O_DIRECT` 直接读盘，逐字节比对并核对 SHA-256。已有文件、有效目录项和两份 FAT 保持不变，清理后 `fsck.fat -n` 通过。普通删除文件只释放簇，日常复制到已用过的区域时速度可能更接近覆盖写入。

## 15 MiB 插拔自动版与彩灯实测

在丝印为 `RP2350USB` 的 16 MiB EF4018 直插板上，独立的 SRAM 灯测程序通过 GPIO22 依次点亮红、绿、蓝。下表列出随后烧录验证的 v0.2.0 插拔自动版产物。板载灯使用 WS2812 协议，色序为 GRB。

| 文件 | 大小 | 用途 |
| --- | ---: | --- |
| [GPIO22 UF2](firmware/rp2350_kbd_drop-fat16-ef4018-15mib-auto-rgb-gp22.uf2) | 67,072 字节 | 复制到 `RP2350` 启动盘 |
| [配套 BIN](firmware/rp2350_kbd_drop-fat16-ef4018-15mib-auto-rgb-gp22.bin) | 33,128 字节 | 对照 UF2 检查固件内容 |
| [SHA256SUMS](firmware/SHA256SUMS) | — | 核对下载文件 |

使用 Pico SDK 2.3.1、picotool 2.3.1 和 Arm GCC 16.2.0 构建。以 `pico2` 为基础板卡，启用 `KBD_FLASH_16M=ON`、`KBD_VOLUME_MIB=15`、`KBD_AUTO_SWITCH=ON` 和 `KBD_WS2812_PIN=22`。完整命令见 [README](README.md#从源码构建)。

在仓库根目录执行以下命令，可校验文件摘要、RP2350 镜像类型、写入地址、兼容块和 UF2 与 BIN 的内容一致性。

```sh
(cd firmware && sha256sum -c SHA256SUMS)
python3 -I verify/verify_uf2.py firmware/rp2350_kbd_drop-fat16-ef4018-15mib-auto-rgb-gp22.uf2
```

### 实板结果

空盘进入键盘模式后黄灯三连闪。短按 RESET 后出现 15 MiB 的 `KBD-DROP`，绿灯常亮。写入 32 KiB 临时文件时绿灯快闪，结束后恢复常亮。按文件读取和直接读取数据扇区的结果均与原内容一致，删除临时文件后 `fsck.fat -n` 通过。

放入 745 字节的 `LEDTEST.TXT` 并断电重插后，电脑识别为 `USB File Keyboard`。红灯先慢闪，约 3 秒后开始输入并快闪，输入完成后常亮。编辑器中可见预期的结束标记。Linux 记录到这一轮 USB 请求数增加 1,514 次，符合文件名、换行和正文共 757 个字符各按下并释放一次的预期。

再次断电插拔时，电脑依次识别为存储盘、键盘。最后短按 RESET 回到存储模式，回读测试文件并比对一致后删除。两份 FAT 一致，空闲簇恢复为 30,463 个，根目录无普通文件，`fsck.fat -n` 通过。

### 调速版实测

本次实测使用 15 MiB GPIO22 插拔自动调速版。烧录使用 [UF2（70,656 字节）](firmware/rp2350_kbd_drop-fat16-ef4018-15mib-auto-rgb-gp22-speed400.uf2)，校验使用[配套 BIN（35,068 字节）](firmware/rp2350_kbd_drop-fat16-ef4018-15mib-auto-rgb-gp22-speed400.bin) 和 [SHA256SUMS](firmware/SHA256SUMS)。在仓库根目录运行以下命令即可核对。

```sh
(cd firmware && sha256sum -c SHA256SUMS)
python3 -I verify/verify_uf2.py firmware/rp2350_kbd_drop-fat16-ef4018-15mib-auto-rgb-gp22-speed400.uf2
```

从 v0.2.0 升级时，固件将旧的 KBA2 切换记录更新为 KBA3，首次进入存储模式，复用原有的 FAT16 卷。刷入后实测为 30,720 个 512 字节扇区，文件系统检查通过。

在同一台 Linux 电脑上，用 `SPEED.TXT`、一次换行及 3,990 个 ASCII 正文字符测试。正文包含重复字符、大小写、数字和标点。每轮共 4,000 个字符，主机 USB 请求计数增加 8,000，符合每个字符按下和释放各一次的预期。窗口计时从首次收到文字开始，到最后一次文本变化为止，不含启动等待时间。

| 设置 | USB 侧观察 | 测试窗口 | 逐字比对 |
| --- | --- | --- | --- |
| 无配置，默认 400 | 这一轮只统计请求总数 | Tk，16.17 秒 | 4,000 / 4,000 一致 |
| `Speed=500`、`Delay=4500` | 约 4.5 秒后开始，约 8 秒发完 | Tk，16.19 秒 | 4,000 / 4,000 一致 |
| 无配置，默认 400 | 约 3 秒后开始，10.003 秒发完，约 399.8 字符/秒 | GTK，24.86 秒 | 4,000 / 4,000 一致 |

第二轮的 `.config.ini` 只带点前缀，未设置 FAT 隐藏属性。速度和等待时间均生效，配置文件名和内容均未进入输入结果。最后移除测试文件，写入带 FAT 隐藏属性的默认配置并直接回读核对。两份 FAT 一致，`fsck.fat -n` 通过。

本次 GTK 窗口出现卡顿，最后仍收齐全部字符。USB 传输完成只能确认按键报告已发送，应用处理速度取决于接收环境。实测用的是短样本，未验证整份 1 MiB 文件在目标编辑器中的完整性。

## 15 MiB 按键版实物验证

[扩容版 UF2](firmware/rp2350_kbd_drop-fat16-ef4018-15mib.uf2) 只包含固件。磁盘共 30,720 个 512 字节扇区。保留 1 个引导扇区，两份 FAT 各占 120 个扇区，根目录占 16 个扇区。文件数据从扇区 257 开始，空盘可用 15,597,056 字节，约 14.87 MiB。

在 EF4018 板上清空目标存储区并烧录后，短按 RESET 可从键盘模式切换到 15 MiB FAT16 存储模式。8 KiB 文件和末扇区（LBA 30719）写入后均直接回读，比对一致。删除临时文件、还原末扇区后，顺序读取全部 30,720 个扇区，`fsck.fat -n` 检查通过。满盘写入和旧卷只读保护另用合成镜像验证。

**单刷 UF2 不会迁移现有文件。** 若新卷首扇区仍为擦除状态且能识别原 EF4018 的 3 MiB 卷，固件会只读提供旧卷。其余非空且格式不兼容的区域会保留数据并报告无介质。实际扩容前需要备份并核验整个重叠区域，再准备 15 MiB 文件系统并恢复文件。

## 3 MiB 按键版实物验证

[已烧录的 EF4018 版 UF2](firmware/rp2350_kbd_drop-fat16-ef4018.uf2) 在启动时枚举为键盘，短按 RESET 后枚举为 `KBD-DROP`。系统识别到 6,144 个 512 字节扇区，合计 3,145,728 字节。FAT16 数据区有 6,079 个簇，共 3,112,448 字节。

已验证 8 KiB 临时文件写入和直接回读，删除测试文件后，两份 FAT、原有有效目录项和已分配簇的内容与测试前一致。最后一次 `fsck.fat -n` 无错误。切换模式前请先安全弹出磁盘。

没有 payload 备用区。正常掉电不会自动清空文件，但正在写 Flash 时断电可能损坏 FAT 或当前文件。修改文件后请在电脑上安全弹出，再按 RESET。

## PC 编译环境

需要：

- Raspberry Pi Pico SDK
- ARM GNU Toolchain，包含 `arm-none-eabi-gcc`
- CMake
- Ninja 或 GNU Make

以下命令构建 EF4018 的 15 MiB 按键版。构建 GPIO22 插拔自动版时，请使用独立构建目录并加上 `-DKBD_AUTO_SWITCH=ON -DKBD_WS2812_PIN=22`。要保留原有 3 MiB 布局，请改用 `-DKBD_VOLUME_MIB=3`。原 4 MiB 板只能构建 3 MiB 卷，并且需要去掉 `-DKBD_FLASH_16M=ON`。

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

当前 CMake 默认使用 `pico2` 作为 RP2350 板卡配置。实测板的 WS2812 彩灯使用 `-DKBD_WS2812_PIN=22`。详见 [RGB 状态灯](README.md#rgb-状态灯)。灯脚与磁盘容量独立配置。

## PC 侧测试

不需要 Pico 硬件即可运行核心输出规则测试：

```sh
mkdir -p build/host
python3 tests/test_file_rules.py
gcc -std=c11 -Wall -Wextra -Werror \
    -Itests -Iinclude tests/test_file_output.c src/file_output.c -lcrypto \
    -o build/host/test_file_output
build/host/test_file_output
bash verify/test_volume.sh
bash verify/test_msc.sh
bash verify/test_pipeline.sh
bash verify/test_hid.sh
```

测试覆盖 ASCII、已经是 Base64 的文本、PNG 二进制和 UTF-8 中文文件。卷测试使用 mtools 和 dosfstools 在临时镜像上验证三种布局、旧卷只读保护和 15 MiB 满盘读写。[自动模式测试](verify/auto.c)对每种布局模拟 256 次连接，并检查倒计时、USB 重置和模式记录异常恢复。HID 测试需要带 TinyUSB 的 Pico SDK，[灯效测试](verify/hid/test_led.c)使用模拟时钟检查灯色、闪烁频率和写入后的 300 毫秒延时。

[MSC 测试](verify/msc.c)使用 Pico SDK 的 TinyUSB 头文件和模拟闪存，检查三种布局下的擦写次数、未对齐写入、跨块读写、越界拒绝、同步和弹出。测试还会模拟编程失败，确认即使写入目标字节正确，相邻页恢复失败也会报错。

[双缓冲测试](verify/pipeline.c)运行 Pico SDK 2.3.1 配套的 TinyUSB MSC 驱动，模拟下一块提前覆盖 USB 接收缓冲区，检查写入数据、命令完成时序、传输和编程失败、USB 复位及重试。

文件输出测试通过 `tests/pico/sha256.h` 使用主机 OpenSSL 的 `libcrypto`，覆盖空文件、多文件、跨扇区数据、分行边界、读取失败和暂停中断。固件只链接 Pico SDK 的实现。

调速测试覆盖点文件过滤、FAT 隐藏属性、配置值范围和无效值回退。HID 测试在模拟的 1 毫秒轮询下分别运行 250、400、450 和 500 字符/秒，每档模拟 30 秒，核对每个字符的按下和释放，并检查主机延迟、短报告、失败回调和超时处理。

## 当前原型限制

- RESET 模式切换依赖 RP2350 `RUN-low` 复位标志。其他板卡需要确认 RESET 线路行为。
- 键盘字符映射使用标准 US HID 键盘布局。
- 文件名按键盘直接输入；非 ASCII 文件名无法通过通用 HID 键盘可靠输入。
- USB VID/PID 使用原型值，正式公开发布前应替换为合法的 VID/PID。
