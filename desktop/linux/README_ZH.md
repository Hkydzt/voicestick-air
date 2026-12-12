# VoiceStick Linux

面向 GNOME 等 Linux 桌面的 GTK4 / libadwaita 客户端。

应用以 StatusNotifierItem 驻留顶栏；常用操作在短菜单中，ASR Key、交互选项、设备外观、
调试设置放在 Adwaita 首选项窗口。

## 安装 Debian 包
从官网下载 Debian 13 (x86-64) 包后：
```sh
sudo apt install ./voicestick_<version>_amd64.deb
```
从应用菜单启动 **VoiceStick**。

## GNOME 顶栏图标
需要 AppIndicator 扩展：
```sh
sudo apt install gnome-shell-extension-appindicator
gnome-extensions enable ubuntu-appindicators@ubuntu.com
```

## 依赖（Debian 13 / Trixie）
```sh
sudo apt install cmake ninja-build g++ pkg-config \
  libgtk-4-dev libadwaita-1-dev libsoup-3.0-dev \
  libopus-dev libx11-dev libxext-dev libxtst-dev libpango1.0-dev \
  libglib2.0-dev libatspi2.0-dev libssl-dev \
  gnome-shell-extension-appindicator
```

## 构建
```sh
cmake -S desktop/linux -B desktop/linux/build -G Ninja
cmake --build desktop/linux/build
ctest --test-dir desktop/linux/build --output-on-failure
desktop/linux/build/VoiceStick
```

## 配置
- `~/.config/voicestick/config.toml`
- `~/.local/share/voicestick/DebugAudio/`
- `~/.local/share/voicestick/VoiceStickApp.log`

首次启动有引导向导；旧的大写目录会自动改名为小写。

## GNOME / Wayland 粘贴
识别文字始终写入剪贴板，然后尝试 AT-SPI 插入；失败时通过 `xdg-desktop-portal` 的远程桌面
键盘共享发送 Ctrl+V。开启“粘贴后按回车”时，会在 120ms 后发送 Enter。
不需要 `wl-copy`、`wtype` 或 `/dev/uinput`。

## 说明
- BLE 使用 BlueZ over D-Bus，用户需加入 `bluetooth` 组。
- 悬浮窗是无边框 GTK4 顶层窗口（GNOME 无 layer-shell）。
- 不含应用自更新；通过包管理器或重新构建升级。
- 共享 C++ 辅助代码位于 `desktop/shared`。
