# VoiceStick 0.6.48

Windows 客户端 + M5Stack StickS3 固件发布（不含 macOS / Linux / C3）。

## 下载

| 文件 | 用途 |
| --- | --- |
| `VoiceStick-0.6.48-windows-x64.zip` | Windows x64 客户端（含 WinUI 设置，解压后运行 `VoiceStick.exe`） |
| `VoiceStick-0.6.48-ota.bin` | 已有 VoiceStick 设备的 OTA 固件（app 镜像） |
| `VoiceStick-0.6.48-merged.bin` | 全新 / 原厂 M5Stack StickS3 首次 USB 烧录（写 `0x0`） |
| `VoiceStick-0.6.48-SHA256SUMS.txt` | 以上三个文件的 SHA-256 |
| `manifest.json` | 固件更新清单（客户端检查更新读取） |

## 本次更新

- 托盘「检查更新…」：从 GitHub 最新 Release 自动获取最新客户端版本与最新固件版本并比较。
- 发现新版客户端：在客户端内点击“是”即可自动下载 `VoiceStick-0.6.48-windows-x64.zip`、校验 SHA-256、解压并在退出后自动覆盖更新、重新启动。
- 发现新版固件：在客户端内点击“是”即可自动下载 OTA 并直接通过 BLE 更新设备。
- 固件 manifest 改从本仓库 GitHub Release 的 `releases/latest/download/manifest.json` 读取。
- 继承 0.6.47：WiFi Agent 提醒按 device_id 隔离，多设备不串台。

## 首次烧录（新板）

先进入下载模式（USB-C 接电脑，长按电源键到绿色 LED 闪烁），然后：

```powershell
python -m esptool --chip esp32s3 -p COM5 -b 460800 --before default-reset --after hard-reset write-flash --erase-all --flash-mode dio --flash-freq 80m --flash-size 8MB 0x0 VoiceStick-0.6.48-merged.bin
```

`--erase-all` 会清掉原厂固件。详阅仓库 docs/flashing-new-sticks3_ZH.md。

## 已有设备 OTA

Windows 客户端 → 设备 → 从本地固件文件更新… → 选 `VoiceStick-0.6.48-ota.bin`。也可在托盘「检查更新…」里直接更新。
