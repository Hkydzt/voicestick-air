# VoiceStick 0.7.2

Windows 客户端 + M5Stack StickS3 固件发布（版本号统一为 0.7.2）。

## 下载

| 文件 | 用途 |
| --- | --- |
| `VoiceStick-0.7.2-windows-x64.zip` | Windows x64 客户端（含 WinUI 设置，解压后运行 `VoiceStick.exe`） |
| `VoiceStick-0.7.2-ota.bin` | 已有 VoiceStick 设备的 OTA 固件（app 镜像） |
| `VoiceStick-0.7.2-merged.bin` | 全新 / 原厂 M5Stack StickS3 首次 USB 烧录（写 `0x0`） |
| `VoiceStick-0.7.2-SHA256SUMS.txt` | 以上三个文件的 SHA-256 |
| `manifest.json` | 固件更新清单（客户端检查更新读取） |

## 本次更新

- 移植 upstream 0.7 Windows 功能：手势菜单（含动画/角度）、语音响应波形（含 dock/倒计时条）、WebView2 游戏窗口 + motion bridge、BLE 断连重连、Ogg Opus 多段包修复、coordinate_frame（right_up_front）。
- 手势菜单槽位动作：Switch App / Pin App / Chrome / Translate。
- Alt+Tab 后台任务切换改用手势菜单同款陀螺仪积分转角检测。
- 蓝牙飞鼠：移植游戏网页 shared/air-mouse.js 算法（OneEuro、1.1dps 死区、34/25 px/deg、精度/甩动曲线）与 SixAxisTracker gEst（Mahony 四元数）；首帧快速校准（免 0.5s 静止等待）。
- 合并 PR #1：UMACode / ChatGPT（Codex）任务完成自动提醒。
- 新增「更新源」设置（update_source）：可选更新仓库（owner/repo，如 Hkydzt/voicestick-air 或 官方 78/voicestick）或自定义 manifest 地址。
- 客户端与固件版本号统一为 0.7.2。
