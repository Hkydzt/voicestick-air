# VoiceStick 0.6.47

Windows 客户端 + M5Stack StickS3 固件发布（不含 macOS / Linux 安装包）。

## 下载

| 文件 | 用途 |
| --- | --- |
| `VoiceStick-0.6.47-windows-x64.zip` | Windows x64 客户端（含 WinUI 设置，解压后运行 `VoiceStick.exe`） |
| `VoiceStick-0.6.47-ota.bin` | 已有 VoiceStick 设备的 OTA 固件（app 镜像） |
| `VoiceStick-0.6.47-merged.bin` | 全新 / 原厂 M5Stack StickS3 首次 USB 烧录（写 `0x0`） |
| `VoiceStick-0.6.47-SHA256SUMS.txt` | 以上三个文件的 SHA-256 |

## 本次更新

- 修复局域网多台同款设备/多个客户端时 WiFi Agent 提醒串台：设备 `agent.pending`/`ack` 携带 `device_id`，客户端只回复已配对设备并按来源地址 unicast，不再向 255.255.255.255 广播；设备每 2.5s 带 ID 轮询。
- 需要客户端和固件一起升级（旧固件不带 device_id 会被新客户端忽略）。
- 继承 0.6.46：主键开始录音延迟约 780ms→120ms，提示音与录音采集不再冲突；含 StickS3 单文件合并固件。

## 首次烧录（新板）

先进入下载模式（USB-C 接电脑，长按电源键到绿色 LED 闪烁），然后：

```powershell
python -m esptool --chip esp32s3 -p COM5 -b 460800 --before default-reset --after hard-reset write-flash --erase-all --flash-mode dio --flash-freq 80m --flash-size 8MB 0x0 VoiceStick-0.6.47-merged.bin
```

`--erase-all` 会清掉原厂固件。详阅仓库 docs/flashing-new-sticks3_ZH.md。

## 已有设备 OTA

Windows 客户端 → 设备 → 从本地固件文件更新… → 选 `VoiceStick-0.6.47-ota.bin`。
