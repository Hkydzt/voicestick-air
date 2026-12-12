# VoiceStick 桌面端

桌面客户端按平台组织：

```text
desktop/
  windows/    # Windows C++/Win32 客户端（当前主要测试客户端）
  macos/      # Swift/AppKit 菜单栏应用
  linux/      # GTK4/libadwaita 客户端
  shared/     # 共享 C++ 手势/倾斜/音频辅助代码与测试
```

当前功能（BLE 空中鼠标、滚轮模式、音效、功耗统计）以 Windows 客户端为主；
macOS/Linux 在协议与手势概念上尽量共用，界面各自实现。

详见 [windows/README_ZH.md](windows/README_ZH.md)、[linux/README_ZH.md](linux/README_ZH.md)。
