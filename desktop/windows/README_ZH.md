# VoiceStick Windows 客户端

Windows 原生 Win32 / C++20 客户端。

## 当前实现要点（0.6.49）

- **仅 BLE 空中鼠标**：二进制 0x11 帧，200Hz、2M PHY、7.5ms 连接间隔，客户端 One-Euro 滤波；
  已移除 WiFi/UDP 鼠标传输。
- **主键三击**切换鼠标模式：主键单击/双击/长按 = 左键单击/双击/按住拖拽；侧键单击 = 右键；
  侧键双击 = 滚轮一格；侧键长按 + 倾斜 = 连续滚轮。
- **普通模式滚轮**：按住主键进入，等待校准提示/“叮”后前后倾斜滚动当前焦点输入框；
  鼠标模式滚轮跟随鼠标光标。
- **提示音 0–100% 音量**：录音启停、鼠标模式进出、校准完成、润色完成、摇一摇删除（仅停止采集后）、
  错误提示。音量存于客户端配置并下发设备。
- **悬浮窗**：深色玻璃、实时 partial、可编辑确认、摇一摇删除、长草稿滚动、从隐藏态恢复时正常显示。
- **功耗统计**：软件估算 mA / 本次 mAh；托盘提示与设备空闲屏显示；连接空闲 5 分钟深睡，
  断开 60 秒深睡。
- 粘贴发送：Claude Desktop 使用 **Ctrl+Enter**，其他程序使用 Enter。

## Windows 支持
支持 64 位 Windows 10 1903/1909 及更新版本（含 Education）。新版系统直接提供 BLE 广播地址类型；
2019 版回退为仅地址的 BLE 连接路径。

## 构建
先退出正在运行的 VoiceStick，然后：
```powershell
$env:CMAKE_BUILD_PARALLEL_LEVEL='1'
tools\build_windows.ps1 -Test
```
产物：`desktop/windows/build-msvc/VoiceStick.exe`。CMake 会下载 libopus（用于 OpenAI Realtime）。
从干净目录构建可加 `-Configure`。

## 配置与日志
- 配置：`%APPDATA%\VoiceStick\config.toml`
- 调试音频：`%LOCALAPPDATA%\VoiceStick\DebugAudio`
- 日志：`%LOCALAPPDATA%\VoiceStick\VoiceStickApp.log`
- 设备事件日志：`%APPDATA%\VoiceStick\device_history.log`

## 功能说明
- 托盘菜单支持发送确认方式（立即/1/2/3/5/10/15 秒/手动）；倒计时中按主键暂停。
- 手动确认可编辑草稿，发送/取消；摇一摇删除支持录音、识别、手动确认阶段。
- 文本插入使用剪贴板 + SendInput；失败时保留草稿并提示“在此粘贴”。
- 设置 → 按键手势：每个按键的单击/双击/三击/长按可映射（默认主键单击录音切换、双击取消/恢复、
  长按滚轮模式、三击鼠标模式；侧键单击聚焦输入框、长按任务切换）。
- 设置包含 ASR 服务商、润色模型/语言、热词、悬浮窗字体与大小、主题强调色、鼠标灵敏度、
  音效音量、调试选项。
- 设备菜单：检查固件更新 / 从本地固件文件更新（.bin，≤3MiB，开发用）/ 查看设备日志。
- 托盘「检查更新…」读取 GitHub 最新 Release 的客户端版本与 `releases/latest/download/manifest.json` 的固件版本；发现新版可自动下载并更新：客户端 zip 校验 SHA-256 解压后由 updater 脚本退出重启完成覆盖，固件 OTA 默认走 WiFi：先查设备 WiFi 状态（未连接提示先 WiFi 配网），客户端下载并校验 OTA，用本地 HTTP server 供设备通过 WiFi 下载更新。