# M5Stack StickS3 新板首次烧录指南

适用于**全新或还在原厂固件**的 M5Stack StickS3（ESP32-S3-PICO-1-N8R8，8MB Flash / 8MB PSRAM，135×240 ST7789，ES8311，BMI270）。目标是把它第一次变成 VoiceStick 设备。

> 只适用于 M5Stack StickS3（`-B build-ui`，`m5stack_stick_s3`）。Magiclick 2P5、VoiceStick C3、SF32 的镜像和分区不同，不要照抄地址。

## 最短路线：烧仓库里的合并固件（推荐）

仓库已提供 **`dist/VoiceStick-0.6.46-merged.bin`**（`0x2BF130` 字节，SHA-256 `1AD48A1584D0F667D90A22A0AC0DA29CF0A32822282A7D7A50929CB5A3D1C52F`）：它已经把下面 4 段按偏移拼成一个文件，直接写到 **`0x0`** 即可，不用再记 4 个地址。

先按“第 1 步”进入下载模式，然后在仓库根目录执行（COM5 换成实际端口；需先打开 ESP-IDF 环境）：

```powershell
cd D:\ESP_Project\voicestick_repo
python -m esptool --chip esp32s3 -p COM5 -b 460800 --before default-reset --after hard-reset write-flash --erase-all --flash-mode dio --flash-freq 80m --flash-size 8MB 0x0 dist\VoiceStick-0.6.46-merged.bin
```

`--erase-all` 会先整片擦除原厂固件，再从 `0x0` 写入合并镜像——新板第一次只需这一条命令（外加进入下载模式）。看到 `Wrote 0x2BF130 bytes ... at 0x00000000`/`Hash of data verified.` 即成功。注意：**合并镜像只能 USB 串口烧，不是 OTA 包**（客户端 OTA 仍选 `voice_stick.bin`）。

如果你的 esptool 不支持 `--erase-all`：先 `python -m esptool --chip esp32s3 -p COM5 erase_flash`，再去掉 `--erase-all` 执行上面命令。下面“手工四段”章节是备用/理解用。

重新生成合并固件（维护者，在 `firmware\build-ui` 目录；PowerShell 里 `@flash_args` 必须加引号）：`python -m esptool --chip esp32s3 merge-bin -o ..\..\dist\VoiceStick-0.6.46-merged.bin "@flash_args"`。

## 为什么新板比较麻烦

- 新板出厂里是 **M5Stack 自己的固件**（UiFlow2 / ESP-Claw 等演示工程），不是 VoiceStick。它的版本号、分区表、NVS 都和我们不同；**不能拿 M5Stack 界面上显示的版本号跟 `VERSION`（当前仓库是 0.6.46）比较**。
- 当前 VoiceStick 用 `firmware/partitions_ota.csv` 的双 OTA 槽布局：

  | 分区 | 起始地址 | 大小 |
  | --- | ---: | ---: |
  | bootloader | `0x0` | — |
  | partition table | `0x8000` | 0x1000 |
  | otadata | `0xD000` | 0x2000 |
  | ota_0（app） | `0x10000` | 0x300000 |
  | ota_1（app） | `0x310000` | 0x300000 |
  | storage | `0x610000` | 0x1F0000 |

- M5Stack 原厂固件、以及早期的单 app 分区表，**没有**我们的 `ota_0` / `ota_1` 3MB 槽。只把 `voice_stick.bin` 写到 `0x10000` 不会改掉 bootloader 正在读的旧分区表和 otadata：可能不启动、仍停在原厂界面，或者以后 OTA 失败。
- 所以第一次必须：**整片擦除 → 按下面 4 个地址写完整 4 段 → 重启**。`erase_flash` 会清掉原厂固件和它的设置，不可恢复（要恢复原厂用 M5Burner / M5Stack 官方固件）。
- 第一次完成后，后续升级走 Windows 客户端的 WiFi OTA 或 BLE「从本地固件文件更新…」即可，**不用再插线、不用再整片擦**。

## 准备

- 一条 **USB-C 数据线**（不是只能充电的线），直接插电脑 USB 口；不要经过无源 Hub。
- 已按仓库 [README_ZH](../README_ZH.md) 的 ESP-IDF v6.x 环境构建过 StickS3：`firmware/build-ui` 里应有
  `bootloader/bootloader.bin`、`partition_table/partition-table.bin`、`ota_data_initial.bin`、`voice_stick.bin`。
- 确认 `firmware/build-ui/flash_args` 内容就是下面这样（每行的路径相对 `firmware/build-ui`）：

```text
--flash-mode dio --flash-freq 80m --flash-size 8MB
0x0 bootloader/bootloader.bin
0x8000 partition_table/partition-table.bin
0xd000 ota_data_initial.bin
0x10000 voice_stick.bin
```

- 先退出 VoiceStick 桌面客户端（蓝牙连接会断开，不影响串口）。

## 第 1 步：进入下载模式

1. 用 USB-C 线把 StickS3 接到电脑。
2. **长按电源键（机身侧面的复位键），直到设备内部绿色 LED 闪烁后松开**，即进入下载模式。单击电源键是开机/复位，双击是关机；进入下载模式必须长按。参考 [M5Stack StickS3 官方说明](https://docs.m5stack.com/zh_CN/core/StickS3)。
3. Windows 打开设备管理器 →「端口（COM 和 LPT）」，应出现 `USB 串行设备 (COMx)`（或 `USB JTAG/serial debug unit (COMx)`）。Windows 10/11 一般自带驱动，不用装 CP210x。
4. 记下 COMx 并确认能连上（COM5 只是示例，换成你的实际端口）：

```powershell
python -m esptool --chip esp32s3 -p COM5 chip_id
```

   应显示 `Chip is ESP32-S3 ...`。找不到端口/连不上：换数据线和 USB 口，拔插后重新长按到绿灯闪；关掉占用串口的软件（串口监视器、mpremote 等）。仍不行，可试试按住按键再插 USB。

## 第 2 步：整片擦除（手工四段法；用合并固件时 `--erase-all` 已包含）

先按 README 打开 ESP-IDF 环境，然后在仓库的 `firmware` 目录执行：

```powershell
$env:IDF_TOOLS_PATH='C:\Espressif'
$env:IDF_PYTHON_ENV_PATH='C:\Espressif\tools\python\v6.0\venv'
. 'C:\esp\6.0\v6.0\esp-idf\export.ps1'
cd D:\ESP_Project\voicestick_repo\firmware
python "$env:IDF_PATH\tools\idf.py" -B build-ui -p COM5 erase-flash
```

如果不用 `idf.py`，等价的是：

```powershell
python -m esptool --chip esp32s3 -p COM5 erase_flash
```

看到 `Erase flash ...` 完成即可。擦完后如果 COM 口消失或报错，重新执行第 1 步长按进入下载模式。

## 第 3 步：手工写入 4 段（备用；推荐用上面的合并固件）

最推荐，在 `firmware` 目录：

```powershell
python "$env:IDF_PATH\tools\idf.py" -B build-ui -p COM5 flash
```

它会读取 `build-ui/flash_args` 自动写这 4 段。也可以直接 esptool（**先 cd 到 `firmware\build-ui`**，因为 `flash_args` 里的路径是相对它的）：

```powershell
cd D:\ESP_Project\voicestick_repo\firmware\build-ui
python -m esptool --chip esp32s3 -p COM5 -b 460800 --before default-reset --after hard-reset write-flash --flash-mode dio --flash-freq 80m --flash-size 8MB '@flash_args'
```

不想用 `@flash_args` 就展开写（同样在 `firmware\build-ui` 目录）：

```powershell
python -m esptool --chip esp32s3 -p COM5 -b 460800 --before default-reset --after hard-reset write-flash --flash-mode dio --flash-freq 80m --flash-size 8MB 0x0 bootloader\bootloader.bin 0x8000 partition_table\partition-table.bin 0xd000 ota_data_initial.bin 0x10000 voice_stick.bin
```

| 地址 | 文件 | 说明 |
| ---: | --- | --- |
| `0x0` | `build-ui/bootloader/bootloader.bin` | 引导程序 |
| `0x8000` | `build-ui/partition_table/partition-table.bin` | 我们的双 OTA 分区表 |
| `0xD000` | `build-ui/ota_data_initial.bin` | 初始 OTA 启动数据 |
| **`0x10000`** | **`build-ui/voice_stick.bin`** | **VoiceStick app 固件（0.6.46）** |

**不要只烧 `voice_stick.bin` 到 `0x10000`**：新板的分区表和 otadata 不是我们的，缺上面 3 段起不来或没有 OTA 槽。也不要改 `--flash-size 8MB` / `--flash-mode dio` / `--flash-freq 80m`。

## 第 4 步：确认成功

- esptool 最后应看到 `Hash of data verified.` 和 `Hard resetting via RTS pin...`。
- 设备自动重启后应出现 VoiceStick 的开机界面；Windows 蓝牙能搜到 `VS-XXXX`。
- 设置里固件版本应为 **0.6.46**。之后日常升级用客户端 WiFi/BLE OTA 即可。

## 常见问题

| 现象 | 原因/处理 |
| --- | --- |
| `Could not open port COMx` / `Access is denied` | 端口号错、线只能充电、或串口被其它程序占用。换线，关掉串口监视器后重试。 |
| `Failed to connect to ESP32-S3: No serial data received` | 没进下载模式。长按电源键到绿色 LED 闪再松；换 USB 口/线；仍不行按住按键再插 USB。 |
| 烧完开机报 `invalid header: 0xffffffff` | app 没写到 `0x10000`，或漏烧 `voice_stick.bin`。重做第 3 步。 |
| 烧完还是原厂 UiFlow / ESP-Claw 界面 | 没有覆盖分区表/otadata。确认先 `erase-flash`，再 4 段都烧（不能只 `app-flash`）。 |
| 想用 Windows 客户端「从本地固件文件更新…」给新板刷 | 不可以。新板还没有 VoiceStick 的 BLE 服务，也没有我们的 OTA 槽；必须先用 USB 按本指南做一次。 |
| 已是旧版 VoiceStick（单 app 分区表） | 同样要 USB 整片擦一次、按上面 4 段烧，才能得到 `ota_0`/`ota_1` 双槽。 |

第一次成功之后：**不要重复全擦**。正常升级不会擦掉配置；再次整片烧（`erase-flash`）才会清掉 Wi-Fi、配对等。