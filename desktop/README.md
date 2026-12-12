# VoiceStick Desktop

Desktop clients are organized by platform:

```text
desktop/
  windows/    # Windows C++/Win32 client (main tested client)
  macos/      # Swift/AppKit menu bar app
  linux/      # GTK4/libadwaita client
  shared/     # shared C++ gesture/tilt/audio helpers and tests
```

The Windows client is the primary target for the current feature set (BLE air-mouse,
wheel mode, sound cues, power statistics). The macOS/Linux clients share protocol and
gesture concepts where practical; platform-specific UI remains separate.

See [windows/README.md](windows/README.md), [windows/README_ZH.md](windows/README_ZH.md),
[linux/README.md](linux/README.md) and [linux/README_ZH.md](linux/README_ZH.md).
