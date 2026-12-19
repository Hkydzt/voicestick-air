# VoiceStick 0.6.46

Windows 客户端 + M5Stack StickS3 固件发布（不含 macOS / Linux 安装包）。

## 下载

| 文件 | 用途 |
| --- | --- |
| `VoiceStick-0.6.46-windows-x64.zip` | Windows x64 客户端（含 WinUI 设置，解压后运行 `VoiceStick.exe`） |
| `VoiceStick-0.6.46-ota.bin` | 已有 VoiceStick 设备的 OTA 固件（app 镜像） |
| `VoiceStick-0.6.46-merged.bin` | 全新 / 原厂 M5Stack StickS3 首次 USB 烧录（写 `0x0`） |
| `VoiceStick-0.6.46-SHA256SUMS.txt` | 以上三个文件的 SHA-256 |

## 本次更新

- 主键单击开始录音的延迟从约 780ms 降到约 120ms。
- 修复开始提示音与录音采集冲突：提示音在录音启动后播放，再重开 ES8311 输入。
- 新增 StickS3 单文件合并固件（bootloader + partition table + otadata + app）。

## 首次烧录（新板）

先进入下载模式（USB-C 接电脑，长按电源键到绿色 LED 闪烁），然后：

```powershell
python -m esptool --chip esp32s3 -p COM5 -b 460800 --before default-reset --after hard-reset write-flash --erase-all --flash-mode dio --flash-freq 80m --flash-size 8MB 0x0 VoiceStick-0.6.46-merged.bin
```

`--erase-all` 会清掉原厂固件。详阅仓库 docs/flashing-new-sticks3_ZH.md。

## 已有设备 OTA

Windows 客户端 → 设备 → 从本地固件文件更新… → 选 `VoiceStick-0.6.46-ota.bin`。
