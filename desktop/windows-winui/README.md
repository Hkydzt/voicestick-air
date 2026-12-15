# VoiceStick.Settings (WinUI 3)

Windows 客户端的 WinUI 3 设置窗口。独立 exe，由 `VoiceStick.exe` 的托盘“设置…”入口启动；退出后主程序重新 `AppConfig::Load()` 应用配置。

## 构建

需要 D 盘上的 .NET 8 SDK（本机用 `D:\ESP_Project\dotnet-sdk8\dotnet.exe`）和 Windows App SDK 1.8 NuGet 包（缓存 `D:\ESP_Project\.nuget\packages`，不装到 C 盘）。

```powershell
powershell -ExecutionPolicy Bypass -File tools\build_settings_winui.ps1
```

脚本把自包含输出复制到 `desktop\windows\build-msvc\winui-settings\`。不要在 publish 后用 `dotnet publish -o`：它不会带 `App.xbf` / `MainWindow.xbf` / `VoiceStick.Settings.pri`，会报 XamlParseException。本脚本直接复制 build 输出（500 个文件，全在 D 盘）。

## 已迁移的设置

识别服务 + API 密钥、热词 + 从历史生成、润色模型/语言/档位/方式、界面显示（字体/字号/输入框大小）、输入与交互（灵敏度/音量）、Agent 提醒（开关/端口）、调试与日志（音频缓存/目录/日志/配置文件夹）。

按键手势编辑器、扫码 Agent、领取试用 API Key 仍未迁移，继续使用旧 Win32 设置窗口的 fallback（把 winui-settings 目录删掉即可回退整窗）。
