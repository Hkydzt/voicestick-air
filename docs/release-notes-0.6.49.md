# VoiceStick 0.6.49

Windows 客户端 + M5Stack StickS3 固件发布。

## 下载

| 文件 | 用途 |
| --- | --- |
| `VoiceStick-0.6.49-windows-x64.zip` | Windows x64 客户端（含 WinUI 设置，解压后运行 `VoiceStick.exe`） |
| `VoiceStick-0.6.49-ota.bin` | 已有 VoiceStick 设备的 OTA 固件（app 镜像） |
| `VoiceStick-0.6.49-merged.bin` | 全新 / 原厂 M5Stack StickS3 首次 USB 烧录（写 `0x0`） |
| `VoiceStick-0.6.49-SHA256SUMS.txt` | 以上三个文件的 SHA-256 |
| `manifest.json` | 固件更新清单（客户端检查更新读取） |

## 本次更新

- 「检查更新…」发现固件更新后，**默认走 WiFi OTA**：确认设备 WiFi 已连接（未连接提示先 WiFi 配网）→ 客户端下载并校验 OTA 到本地 HTTP server → 设备通过 WiFi 下载并更新。不再默认 BLE。
- 保留 0.6.48：客户端内自动下载安装新版客户端、客户端内直接更新固件、托盘「检查更新…」读 GitHub 最新 Release 与 `manifest.json`。

## 首次烧录（新板）

先进入下载模式（USB-C 接电脑，长按电源键到绿色 LED 闪烁），然后：

```powershell
python -m esptool --chip esp32s3 -p COM5 -b 460800 --before default-reset --after hard-reset write-flash --erase-all --flash-mode dio --flash-freq 80m --flash-size 8MB 0x0 VoiceStick-0.6.49-merged.bin
```

`--erase-all` 会清掉原厂固件。详阅仓库 docs/flashing-new-sticks3_ZH.md。

## 已有设备 OTA

Windows 客户端 → 托盘「检查更新…」→ 固件更新（默认 WiFi）。也可「设备 → 从本地固件文件更新…」选 `VoiceStick-0.6.49-ota.bin`。
