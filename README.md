# RP2350 KBD Drop

**RP2350 KBD Drop 是一款 USB 键盘模拟工具。** 需要向内网设备录入配置片段、设备清单等文本，又不方便直接传文件时，可以让 RP2350 替你逐字输入。

适用于允许使用外接 USB 键盘的场景。两台电脑之间无需网络连接，内网设备也无需安装专用接收软件。

1. **在自己的电脑上当 U 盘用。** 让板子进入存储模式，把文本文件拷到 `KBD-DROP` 根目录，安全弹出后拔下板子。
2. **在内网设备上当键盘用。** 先把光标放在空白文本编辑器里，再插入板子。内网设备会识别出一个标准 USB 键盘（HID）。插拔自动版默认在键盘就绪 3 秒后开始输入，按键版则由你短按 **BOOT** 开始输入。

**[v0.5.0 Base64 分行与 SHA-256 校验版](https://github.com/tsaitang404/rp2350-kbd-drop/releases/tag/v0.5.0)** 先输入文件名，第二行输入原文件的 SHA-256，第三行起输入正文。普通 ASCII 文本原样输入，含中文的文件和二进制文件会整体转成 Base64 文本，需解码才能还原。v0.4.0 及更早的 Release 固件省略哈希行。详见[输入示例](#输入示例)。

[选择固件](#选择固件) · [插拔自动版](#插拔自动版) · [输入速度与等待时间](#输入速度与等待时间) · [RGB 状态灯](#rgb-状态灯) · [首次使用](#首次使用) · [输入示例](#输入示例) · [容量与迁移](#容量与迁移) · [从源码构建](#从源码构建) · [常见问题](#常见问题)

## 选择固件

下表固件面向 **RP2350 + 16 MiB Flash（JEDEC ID 为 `EF 40 18`）**。如果你的 `RP2350USB` 直插板和实测板一样，彩灯接在 **GPIO22**，可直接下载插拔自动版。希望手动开始输入时选按键版。已有 3 MiB 卷且希望继续读写原文件时选 3 MiB 版。

| 固件下载 | FAT16 空盘可用空间 | 实板验证 |
| --- | ---: | --- |
| [15 MiB 插拔自动版 · GPIO22 · Base64 分行与 SHA-256 校验 UF2（v0.5.0）](https://github.com/tsaitang404/rp2350-kbd-drop/releases/download/v0.5.0/rp2350_kbd_drop-fat16-ef4018-15mib-auto-rgb-gp22-speed400-pipeline-sha256.uf2) · [SHA256SUMS](https://github.com/tsaitang404/rp2350-kbd-drop/releases/download/v0.5.0/SHA256SUMS) · [`.config.ini` 示例](https://raw.githubusercontent.com/tsaitang404/rp2350-kbd-drop/v0.5.0/examples/.config.ini) | 约 14.87 MiB | [Vim 收到 416,340 个 Base64 字符，解码后 312,254 字节逐字节一致](PC_BUILD_CONTEXT.md#sha-256-与-base64-分行实板验证) |
| [15 MiB 插拔自动双缓冲版 · GPIO22 彩灯 UF2（v0.4.0）](https://github.com/tsaitang404/rp2350-kbd-drop/releases/download/v0.4.0/rp2350_kbd_drop-fat16-ef4018-15mib-auto-rgb-gp22-speed400-pipeline.uf2) · [SHA256SUMS](https://github.com/tsaitang404/rp2350-kbd-drop/releases/download/v0.4.0/SHA256SUMS) · [`.config.ini` 示例](https://raw.githubusercontent.com/tsaitang404/rp2350-kbd-drop/v0.4.0/examples/.config.ini) | 约 14.87 MiB | [1 MiB 新写入 261.84 KiB/s，覆盖 120.32 KiB/s，15 次文件校验通过](PC_BUILD_CONTEXT.md#双缓冲版写入实测) |
| [15 MiB 插拔自动调速版 · GPIO22 彩灯 UF2（v0.3.0）](https://github.com/tsaitang404/rp2350-kbd-drop/releases/download/v0.3.0/rp2350_kbd_drop-fat16-ef4018-15mib-auto-rgb-gp22-speed400.uf2) · [SHA256SUMS](https://github.com/tsaitang404/rp2350-kbd-drop/releases/download/v0.3.0/SHA256SUMS) · [`.config.ini` 示例](https://raw.githubusercontent.com/tsaitang404/rp2350-kbd-drop/v0.3.0/examples/.config.ini) | 约 14.87 MiB | [默认 400 和配置 500 字符/秒，每轮 4,000 个字符逐字一致](PC_BUILD_CONTEXT.md#调速版实测) |
| [15 MiB 插拔自动版 · GPIO22 彩灯 UF2（v0.2.0）](https://github.com/tsaitang404/rp2350-kbd-drop/releases/download/v0.2.0/rp2350_kbd_drop-fat16-ef4018-15mib-auto-rgb-gp22.uf2) · [SHA256SUMS](https://github.com/tsaitang404/rp2350-kbd-drop/releases/download/v0.2.0/SHA256SUMS) | 约 14.87 MiB | [插拔切换、3 秒后输入、六种灯效、32 KiB 文件读写](PC_BUILD_CONTEXT.md#15-mib-插拔自动版与彩灯实测) |
| [15 MiB 按键版](firmware/rp2350_kbd_drop-fat16-ef4018-15mib.uf2) | 约 14.87 MiB | [文件读写、末扇区读写和全盘顺序读取](#15-mib-按键版实物验证) |
| [3 MiB 按键版](firmware/rp2350_kbd_drop-fat16-ef4018.uf2) | 约 2.97 MiB | [USB 枚举、RESET 切换、8 KiB 文件写入与直接回读](PC_BUILD_CONTEXT.md#3-mib-按键版实物验证) |

- **v0.5.0 校验版**保留 [v0.4.0 双缓冲版](https://github.com/tsaitang404/rp2350-kbd-drop/releases/tag/v0.4.0) 的写入优化，新增原文件 SHA-256 和 [Base64 分行与停顿](#base64-分行与停顿)。也可选用 [v0.3.0 调速版](https://github.com/tsaitang404/rp2350-kbd-drop/releases/tag/v0.3.0) 或 [v0.2.0 原版](https://github.com/tsaitang404/rp2350-kbd-drop/releases/tag/v0.2.0)。
- **GPIO22 插拔自动版**的 UF2 和 `SHA256SUMS` 均直接链接到对应版本的 Release。把同一行的两个文件下载到同一目录，在 Linux 下运行 `sha256sum -c SHA256SUMS`，确认对应的 UF2 显示 `OK`。
- **按键版**在 GitHub 文件页选择 **Download raw file**，可对照[仓库校验清单](firmware/SHA256SUMS)核对文件，也可从 [v0.1.0 Release](https://github.com/tsaitang404/rp2350-kbd-drop/releases/tag/v0.1.0) 下载。

拖拽烧录只需要 `.uf2`。使用 4 MiB Flash 的开发板请按[构建配置](#从源码构建)自行编译。

> [!IMPORTANT]
> **已有 3 MiB 卷时，单刷 15 MiB 固件不会自动扩容。** 两版存储区重叠。扩容版识别到符合条件的旧卷时会以只读方式打开，方便复制文件。更换布局前请先阅读[容量与迁移](#容量与迁移)。

## 插拔自动版

首次刷入自动版、从按键版升级，或从 v0.2.0 升级到新版时，设备先进入存储模式。烧录后若已显示 `KBD-DROP`，这就算第一次连接。**从 v0.3.0 或 v0.4.0 升级到同容量的校验版会保留文件和切换记录，烧录后可能直接进入键盘模式。** 盘中已有文件时，请在烧录前准备好空白编辑器。

> [!WARNING]
> 键盘模式会向当前焦点窗口自动输入，内容可能包含回车和 Tab。重插前请把光标放在空白文本编辑器中。红灯慢闪期间拔下板子可以取消本次输入，下次插入回到存储模式。

| 连接顺序 | 设备行为 | 使用方法 |
| --- | --- | --- |
| 第 1、3、5… 次 | 显示 `KBD-DROP` 存储盘 | 将文件放到根目录，安全弹出后拔下 |
| 第 2、4、6… 次 | 显示 `USB File Keyboard` | 键盘连续就绪后，默认等待 3 秒，自动输入一遍文件名和内容 |

自动版在断电重插时切换。仅充电、未完成 USB 识别时不计次。倒计时期间 USB 挂起或重新枚举会重新计时。保持供电时，一旦开始输出就不会自动重播。短按 **RESET** 可回到存储模式。

## 输入速度与等待时间

> [!IMPORTANT]
> [v0.5.0 校验版](https://github.com/tsaitang404/rp2350-kbd-drop/releases/download/v0.5.0/rp2350_kbd_drop-fat16-ef4018-15mib-auto-rgb-gp22-speed400-pipeline-sha256.uf2)、[v0.4.0 双缓冲版](https://github.com/tsaitang404/rp2350-kbd-drop/releases/download/v0.4.0/rp2350_kbd_drop-fat16-ef4018-15mib-auto-rgb-gp22-speed400-pipeline.uf2) 和 [v0.3.0 调速版](https://github.com/tsaitang404/rp2350-kbd-drop/releases/download/v0.3.0/rp2350_kbd_drop-fat16-ef4018-15mib-auto-rgb-gp22-speed400.uf2) 共用 `Speed` 和 `Delay` 设置。v0.2.0 和 v0.1.0 固件不读取调速配置，可能会把仅以点开头的文件也输入到窗口。

这三版默认每秒输入 **400 个字符**。右键点击 [v0.5.0 的 `.config.ini` 配置示例](https://raw.githubusercontent.com/tsaitang404/rp2350-kbd-drop/v0.5.0/examples/.config.ini)，选择“链接另存为”，以原名 `.config.ini` 保存到 `KBD-DROP` 根目录。用纯文本编辑器修改后安全弹出，下次进入键盘模式时生效，无需重刷。

如果从 Release 附件下载了 `default.config.ini`，请先改名为 `.config.ini`，保留开头的点。直接复制 `default.config.ini` 会让固件把配置内容当作正文输入。

```ini
[Keyboard]
Speed=400
Delay=3000
Base64LineLength=256
Base64LineDelay=20
```

| 设置 | 范围 | 作用 |
| --- | --- | --- |
| `Speed` | 1–500，单位为字符/秒 | 控制文件名、哈希和正文的输入速度。接收端出现错漏时可先降到 250。 |
| `Delay` | 1000–60000，单位为毫秒 | 仅用于插拔自动版，控制键盘就绪后等待多久开始输入。 |

文件使用 ASCII 或 UTF-8，最多 4 KiB。删除文件即可恢复默认值。单项缺失或数值越界时，该项使用默认值。

**红灯常亮时，板子已发完按键，编辑器可能还在处理输入。** [实板测试](PC_BUILD_CONTEXT.md#调速版实测)中，默认档发出 4,000 个字符用了约 10 秒，两个测试窗口显示完分别用了约 16 秒和 25 秒。请等文字停止变化并核对末尾，再切换窗口或保存。若编辑器卡顿，可将 `Speed` 降至 250 或 150，先用一小段已知文本做比对。

固件统一跳过根目录下以点开头的文件、带 FAT 隐藏或系统属性的文件和子目录。`.config.ini` 不会被输入。去掉开头的点后，普通的 `CONFIG.INI` 会按待输入文件处理。盘内只有配置文件时，黄灯三连闪表示没有待输入的文件。

### Base64 分行与停顿

校验版默认每输入 256 个 Base64 字符按一次 Enter，松开后再等 20 毫秒，减轻编辑器处理超长单行的负担。只有后面还有内容时才会换行。普通 ASCII 文本和已有的 Base64 文本保持原样。v0.4.0 和 v0.3.0 会忽略下列两项配置。

可以在 [`.config.ini` 示例](https://raw.githubusercontent.com/tsaitang404/rp2350-kbd-drop/v0.5.0/examples/.config.ini) 的 `[Keyboard]` 下调整这两项。旧配置里没有这两项时使用默认值。

| 设置 | 默认值 | 调整方法 |
| --- | --- | --- |
| `Base64LineLength` | `256` | 每行 4–4096 个字符，须为 4 的倍数。设为 `0` 可关闭分行和行间停顿。 |
| `Base64LineDelay` | `20` | 每次自动换行后额外等待 0–1000 毫秒。设为 `0` 可保留分行并取消停顿。 |

接收时请关闭编辑器的自动缩进和自动硬换行。将单个文件的完整输入保存为 `received.txt`，保留前两行。对 v0.5.0 生成的 Base64，可在 Linux 下从第三行开始解码，将结果与第二行的 SHA-256 比对。命令兼容 LF 和 CRLF 换行。

```sh
sed -n '2p' received.txt
tail -n +3 received.txt | tr -d '\r\n' | base64 --decode > restored.bin
sha256sum restored.bin
```

原文件在手边时，可在仓库根目录运行 `python3 -I verify/verify_base64.py received.txt wink-sender.html`，检查文件名、第二行哈希和解码后的每个字节。将 `wink-sender.html` 换成对应的原文件路径。加上 `--output restored.html` 会在验证通过后创建新文件，已有文件不会被覆盖。

严格解码器可能拒绝换行。如果接收端要求单行且无法预处理，请设 `Base64LineLength=0`。分行能缩短每行的长度，仍需核对文件完整性。

## RGB 状态灯

GPIO22 版通过一颗 WS2812 彩灯显示当前状态。每个启用的颜色通道使用 38/255 的亮度，约 15%。

| 状态 | 灯光 |
| --- | --- |
| 存储盘空闲或读取中 | 绿灯常亮 |
| 正在写入 | 绿灯每秒闪 5 次，最后一次写入结束 300 毫秒后恢复常亮 |
| 键盘就绪后等待输入（默认 3 秒） | 红灯每秒闪 1 次 |
| 正在输入 | 红灯每秒闪 5 次 |
| 输入完成 | 红灯常亮 |
| 没有可输入的文件、读写失败或模式记录异常 | 黄灯连闪 3 次，停顿后重复 |

绿灯常亮只表示设备当前没有处理写入。拔下前仍需在电脑上安全弹出存储盘。

**实测的 `RP2350USB` 直插板（16 MiB）使用 GPIO22**，与 [Pico SDK 的 nologo_rp2350_usb 定义](https://github.com/raspberrypi/pico-sdk/blob/2.3.1/src/boards/include/boards/nologo_rp2350_usb.h#L32-L35)一致。该板在 GPIO22 上能依次显示红、绿、蓝，使用 GPIO16 和 GPIO29 均未点亮。实板已确认存储、写入、倒计时、输入、完成和空盘提示的灯效。闪烁频率和写入延时通过模拟时钟测试。

其他板卡需按实际接线设置 `KBD_WS2812_PIN`。每份 RGB 固件只驱动一个灯脚。省略该选项时沿用单色灯。

## 首次使用

### 1. 烧录固件

1. 确认板卡型号和 Flash 容量。板上有需要保留的数据时，先备份并核验。
2. 按住 **BOOT**（部分板卡标为 **BOOTSEL**）插入 USB，随后松开按键。
3. 将选好的 `.uf2` 文件复制到名为 `RP2350` 的启动盘。复制完成后，设备会自动重启。若重刷已有自动版，请提前打开空白文本编辑器，复制后立即把光标移到编辑区。

### 2. 放入文件

已看到 `KBD-DROP` 时直接打开。若只看到 `USB File Keyboard`，短按一次 **RESET** 回到存储模式。将要输入的文件放在**根目录**。第一次可以只放一个 `01.TXT`，内容写成 `device_id=LAB-01`。

在系统中**安全弹出** `KBD-DROP`，等待写入完成后拔下板子。若在同一台电脑上测试按键版，也可以保持连接，短按 **RESET** 切回键盘模式。

### 3. 开始输入

在目标电脑上打开空白的纯文本编辑器，把光标放到编辑区，切换到美式英文键盘布局并关闭 Caps Lock。

- **插拔自动版**直接插入，无需按键。红灯默认慢闪约 3 秒后开始输入，输入期间快闪，完成后常亮。再次拔插回到存储模式。
- **按键版**正常插入后默认进入键盘模式。确认编辑器仍有焦点，再短按 **BOOT** 开始输入。

> [!TIP]
> `RP2350` 是刷写固件用的启动盘，`KBD-DROP` 是日常放文件的存储盘。若误进启动盘，松开 BOOT 后短按 RESET，按当前设备名称判断模式。

## 输入示例

假设根目录中有两个 UTF-8 文件，均无 BOM，末尾无换行。

| 文件名 | 文件内容 |
| --- | --- |
| `01.TXT` | `device_id=LAB-01` |
| `02.TXT` | `你好` |

使用当前源码编译的自动版或按键版时，编辑器中会出现以下内容。

```text
01.TXT
08eafc503ee70c377a387cd814be29104dafa02a1fa0d4887c46f84e499cbfc8
device_id=LAB-01
02.TXT
670d9743542cae3ea7ebe36af56bd53648b0a1126162e78d81a32934a711302e
5L2g5aW9
```

要保存第一份配置，只需在编辑器中保留 `device_id=LAB-01` 这一行，核对后另存为 `01.TXT`。第二份文件中的“你好”以 Base64 文本 `5L2g5aW9` 输入。

- 固件按文件名的字节顺序排列根目录中的普通文件。它跳过子目录、隐藏和系统文件。建议用 `01`、`02` 这样的前缀控制顺序。
- **文件名请使用可打印 ASCII 字符**。非 ASCII 文件名会中断这一批输入。文件内容可以包含任意字节。
- 固件优先检查 PNG、JPEG、ZIP、PDF 等已知二进制文件头。匹配时输出 Base64。其余文件若仅含可打印 ASCII、Tab、CR 或 LF，则直接输入，否则也输出 Base64。普通 Base64 文本可直接输入。
- 哈希行固定为 64 个小写十六进制字符。固件对原文件的全部字节计算 SHA-256，文件名、编码和分行均不参与计算。
- 相邻文件之间补足一次换行，CRLF 只产生一次 Enter。最后一个文件结束后不额外按 Enter。直接输入的 ASCII 文本若被编辑器改了换行格式或补了末尾换行，保存后的哈希也会改变。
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

### 15 MiB 按键版实物验证

在 EF4018 板上清空目标存储区并烧录 15 MiB 版后，Linux 先识别到 `USB File Keyboard`。短按 **RESET** 后，系统识别到可读写的 `KBD-DROP`，容量为 **15 MiB（15,728,640 字节）**。

| 实测项目 | 结果 |
| --- | --- |
| 文件读写 | 写入 8 KiB 临时文件，直接回读内容逐字节一致。删除文件后，两份 FAT 均恢复到测试前的状态。 |
| 末扇区读写 | 最后一个扇区（LBA 30719）写入与回读一致，测试后已还原，文件系统元数据未变。 |
| 全盘读取 | 顺序读完全部 30,720 个扇区，`fsck.fat -n` 复查无错误。 |

满盘写入和旧卷只读保护通过了[本机镜像测试](verify/test_volume.sh)。

## 从源码构建

需要带 TinyUSB 的 Raspberry Pi Pico SDK、`arm-none-eabi-gcc`、CMake、Ninja 和 Python 3。此项目使用 Pico SDK 2.3.1、picotool 2.3.1 和 ARM GCC 16.2.0 完成过构建。请先将 `PICO_SDK_PATH` 指向本机 SDK 目录。

以下示例构建 EF4018 的 15 MiB 按键版。不同配置建议使用独立构建目录。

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

以下命令为上述 `RP2350USB` 实测板构建 15 MiB 插拔自动校验版，启用 GPIO22 彩灯和双缓冲。使用 Pico SDK 2.3.1 配套的 TinyUSB 时，CMake 会显示 `MSC: double-buffered WRITE(10)`。如果 MSC 驱动源码与已验证版本不匹配，构建会提示并回退到[同步写入](PC_BUILD_CONTEXT.md#存储写入优化)。

```sh
cmake -S . -B build/auto-15m -G Ninja \
  -DPICO_BOARD=pico2 -DPICO_PLATFORM=rp2350 \
  -DKBD_FLASH_16M=ON -DKBD_VOLUME_MIB=15 -DKBD_AUTO_SWITCH=ON \
  -DKBD_WS2812_PIN=22 -DKBD_MSC_PIPELINE=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/auto-15m --parallel
python3 -I verify/verify_uf2.py build/auto-15m/rp2350_kbd_drop.uf2
```

`pico2` 是本项目的基础板卡配置。移植到其他板卡时，请核对 QSPI Flash、BOOTSEL、RESET 的 RUN-low 信号和 LED 引脚。EF4018 版在写入模式记录或初始化卷之前会检查芯片 ID。ID 不匹配时会返回 BOOTSEL。

### 本机测试

以下命令可在 Linux 上从仓库根目录运行。C 测试使用主机 GCC，文件输出测试用 OpenSSL 的 `libcrypto` 模拟 SHA-256，卷测试需要 `mtools` 和 `dosfstools`，MSC 和 HID 模拟测试需要配置好 `PICO_SDK_PATH`。存储测试使用临时磁盘镜像和模拟闪存，无需连接板子。

```sh
(cd firmware && sha256sum -c SHA256SUMS)
python3 -I verify/verify_uf2.py firmware/rp2350_kbd_drop-fat16-ef4018-15mib-auto-rgb-gp22-speed400-pipeline-sha256.uf2
python3 -I verify/verify_uf2.py firmware/rp2350_kbd_drop-fat16-ef4018-15mib-auto-rgb-gp22-speed400-pipeline.uf2
python3 -I verify/verify_uf2.py firmware/rp2350_kbd_drop-fat16-ef4018-15mib-auto-rgb-gp22-speed400.uf2
python3 -I verify/verify_uf2.py firmware/rp2350_kbd_drop-fat16-ef4018-15mib-auto-rgb-gp22.uf2
python3 -I tests/test_file_rules.py
mkdir -p build/host
gcc -std=c11 -Wall -Wextra -Werror -Itests -Iinclude \
  tests/test_file_output.c src/file_output.c -lcrypto -o build/host/test_file_output
build/host/test_file_output
bash verify/test_volume.sh
bash verify/test_msc.sh
bash verify/test_pipeline.sh  # 使用 Pico SDK 2.3.1 配套的 TinyUSB
bash verify/test_hid.sh
```

更多构建说明与实物测试记录见 [PC_BUILD_CONTEXT.md](PC_BUILD_CONTEXT.md)。文件分类、存储布局和键盘映射分别在 [file_output.c](src/file_output.c)、[flash_volume.c](src/flash_volume.c) 和 [keyboard.c](src/keyboard.c) 中实现。

## 常见问题

| 现象 | 优先检查 |
| --- | --- |
| 插入后只看到键盘 | 短按 RESET 即可回到存储模式。自动版默认在键盘就绪 3 秒后开始输入。 |
| 插拔后没有自动输入 | 确认下载的是文件名带 `auto-rgb-gp22` 的固件，且 USB 已断电重插。绿灯常亮表示仍在存储模式。 |
| 黄灯三连闪 | 先检查根目录中是否有可输入的普通文件。若有文件仍报错，再检查文件名、文件系统和 USB 连接。 |
| 设备可用但彩灯不亮 | 确认使用彩灯固件，核对实板灯脚和 `KBD_WS2812_PIN` 是否一致。仅凭排针上缺少某个 GPIO 无法确定灯脚。 |
| U 盘显示 0 B、无介质或提示格式化 | 先取消格式化，确认固件与 Flash 布局匹配，并检查旧数据是否触发非空保护。 |
| 刷了 15 MiB 版仍显示只读 3 MiB | 固件识别到旧卷。先备份原文件，再按迁移说明处理。 |
| 按 BOOT 没有输出或中途停止 | 检查根目录是否有普通文件、文件名是否全为 ASCII，以及编辑器是否一直处于焦点。 |
| 标点或大小写不对 | 使用美式英文键盘布局，关闭输入法转换和 Caps Lock。 |

## 相关项目

[wink](https://github.com/tsaitang404/wink) 通过屏幕和摄像头离线传输文件。发送端显示连续的二维码，接收端扫码还原文件。
