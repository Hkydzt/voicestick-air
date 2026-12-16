# VoiceStick.Settings (WinUI 3)

Windows 客户端的 WinUI 3 设置窗口。独立 exe，由 `VoiceStick.exe` 的托盘“设置…”入口启动；退出后主程序重新 `AppConfig::Load()` 应用配置。

## 构建

需要 D 盘上的 .NET 8 SDK（本机用 `D:\ESP_Project\dotnet-sdk8\dotnet.exe`）和 Windows App SDK 1.8 NuGet 包（缓存 `D:\ESP_Project\.nuget\packages`，不装到 C 盘）。

```powershell
powershell -ExecutionPolicy Bypass -File tools\build_settings_winui.ps1
```

脚本把自包含输出复制到 `desktop\windows\build-msvc\winui-settings\`。不要在 publish 后用 `dotnet publish -o`：它不会带 `App.xbf` / `MainWindow.xbf` / `VoiceStick.Settings.pri`，会报 XamlParseException。本脚本直接复制 build 输出（500 个文件，全在 D 盘）。

## 已迁移的设置

识别服务 + API 密钥、热词 + 从历史生成、润色模型/语言/档位/方式、界面显示（字体/字号/输入框大小）、输入与交互（灵敏度/音量）、Agent 提醒（开关/端口/扫描检测+复选框选择）、调试与日志（音频缓存/目录/日志/配置文件夹）。



## 剩余功能

- 按键手势：ContentDialog 编辑副键单击/双击/长按 + 姿态控制开关与四方向动作（与旧 Win32 对话框一致）
- 扫描本机 Agent：进程/PATH/配置目录识别 Claude Desktop、Claude Code、DeepSeek Harness、Codex CLI、Gemini CLI、Copilot CLI、Cursor、Windsurf、OpenCode、Aider、Qwen Code、Cline、Roo Code、Kilo Code、Continue、Trae；结果以 CheckBox 列表让用户勾选，写入 agent_notify_agents
- 领取试用 API Key：POST /voicestick/api-key/apply（从 voicestick_cloud_url 推导），成功时回填并隐藏按钮，返回 url 时用默认浏览器打开

至此旧 Win32 设置对话框的功能已全部在 WinUI 3 设置窗口实现；旧窗口仅作为找不到 winui-settings 目录时的 fallback。