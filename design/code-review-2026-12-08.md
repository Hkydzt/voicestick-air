# VoiceStick 代码 Review 报告

- 日期：2026-12-08
- 基线：branch `battery-estimation`，HEAD `ac6b018`
- 范围：当前工作区未提交改动（35 个 tracked 文件，约 1813 insertions / 608 deletions），含 Windows 客户端、固件 UI、BLE、OTA、本地固件选择
- 审查方式：逐文件 review + 针对性静态检查 + Windows 编译/测试 + 三套固件构建

## 结论

未发现 P0/Critical 问题。发现并修复了会影响实际使用或发布的问题：开机扫描线不可见、电池正极被裁剪、ASR partial 反复触发状态淡入、确认面板显示英文指令、紧凑布局确认态压住顶栏、本地 OTA 并发竞态、固件更新取消误判、错误详情截断、未授权断连触发快速广播、NimBLE host reset 状态残留、本地固件未校验芯片型号。

Windows 与三套 StickS3 固件构建通过，Windows 单元测试退出码 0。固件 UI、开机音、BLE 重连、白屏修复仍需设备回线后实机复验。

## 已修复

### 固件

| 严重度 | 位置 | 问题 | 修复 |
|---|---|---|---|
| High | `firmware/boards/shared/ui_status/ui_status.c:892` | `s_boot_scan` 背景不透明度为 `LV_OPA_TRANSP`，开机扫描线始终不可见 | 改为 `LV_OPA_COVER` |
| High | `firmware/boards/shared/ui_status/ui_status.c:741-743` | 电池正极凸点挂在 `s_battery_shell` 下且 x 超出父宽，被默认裁剪 | 改挂 `s_top_bar`，保留圆角/70% 不透明度 |
| Medium | `firmware/boards/shared/ui_status/ui_status.c:683-700` | 每次 ASR partial 都重启 180ms 状态淡入，文字闪烁 | `set_scene()` 仅 `scene_changed` 时 `render_current_locked()` |
| Medium | `firmware/boards/shared/ui_status/ui_status.c:648` | Windows/Linux 确认面板发英文 `Press to send` / `Confirm or cancel`，界面显示英文 | 映射为中文 `确认后粘贴到\n当前输入框` |
| Medium | `firmware/boards/shared/ui_status/ui_status.c:596` | 128×128 紧凑布局确认面板 108×50、y=8 覆盖 16px 顶栏和电量 | 确认态隐藏顶栏 |
| Medium | `firmware/boards/shared/es8311_input/audio_feedback.c:221` | `speaker_enable(false)` 返回值被忽略，功放可能持续使能 | 检查返回值，失败记录 `ESP_LOGE` 并返回错误 |
| Medium | `firmware/components/voice_ble/voice_ble.c:1042-1059` | 未授权 peer 被断开也启动 25s/100ms 快速广播，可被反复触发 | 仅在 `was_connected` 时 `begin_fast_reconnect_window()` |
| Medium | `firmware/components/voice_ble/voice_ble.c:1201-1209` | NimBLE host reset 只打日志，不清连接状态、不停 MTU fallback、不回调断开 | 新增 `clear_connection_state()`，统一清理连接/订阅/OTA/配对状态 |

### Windows

| 严重度 | 位置 | 问题 | 修复 |
|---|---|---|---|
| High | `desktop/windows/src/win32_app.cc:143-175` | 本地 OTA 只校验魔数/项目名前缀，未校验芯片型号 | 读取镜像 0x0C chip id，按硬件型号比对后再确认 |
| Medium | `desktop/windows/src/voice_stick_coordinator.cc:392-417` | `UpdateFirmwareFromFile` 检查 `firmware_download_in_flight_` 但不置位，与在线下载竞态 | 在传输互斥量内置位，completion lambda 复位 |
| Medium | `desktop/windows/src/firmware_update_dialog.cc:111-117` | 用精确中文串 `固件更新已取消。` 判断取消，文案改动会误显示失败 | 增加 `cancelled_` 布尔状态 |
| Medium | `desktop/windows/src/firmware_update_dialog.cc:230` | `detail_label_` 390×52，长错误/中文说明被截断 | 高度 52→80，同步调整进度条与按钮位置 |
| Low | `desktop/windows/src/ble_central_win.cc:172-177` | 扫描启动失败提示末尾仍是英文 | 改为中文 |

## 仍需关注（未改）

1. **P2 紧凑布局包围盒轻叠**：`ui_status.c:837` 状态字 y=85，Ø74/cy=54 外环包围盒底约 y=91；预览图视觉上可接受，实机需确认是否压住外环下缘。
2. **P2 确认面板长文本裁切**：`ui_status.c:876` 正文高度固定 46px（紧凑 22px），`main.c` 允许 95 字符时可能被裁切。建议限制协议文本长度或按字数缩小字号。
3. **P2 开机音阻塞启动**：`ui_status.c:1135` 在 `ui_status_init()` 内同步播放 0.9s 开机音，`main.c:1722` 的 `voice_ble_init()` 被推迟约 1 秒。若首连速度敏感，建议改为异步任务播放。
4. **P2 本地 OTA 未校验 SHA-256**：已校验 chip id，但本地文件由用户选择，未做镜像哈希校验；如需防损坏/防替换可补 SHA-256。
5. **P3 其他**：`s_device_name` 复制在锁外（数据竞争）、LVGL draw buffer 分配失败泄漏、`lv_timer_create` 未判空。
6. **P1 交付风险（非代码缺陷）**：以下构建必需文件仍未跟踪，干净 checkout 会编译失败，提交前必须 `git add`：
   - `firmware/boards/shared/ui_status/ui_fonts.h`
   - `firmware/boards/shared/ui_status/fonts/`
   - `firmware/boards/shared/es8311_input/audio_feedback.c`
   - `firmware/components/board_api/board_speaker.c`

## 构建与测试

| 产物 | 大小 | 时间 | SHA-256 |
|---|---:|---|---|
| `firmware/build/voice_stick.bin` | 1,908,848 B | 2026-12-08 00:57:58 | `2FA723837D9BC37B05A643DB77F9DC84B7BD8A65E0EF384B7C605A28A6FD1ED2` |
| `firmware/build-ui/voice_stick.bin` | 1,908,848 B | 2026-12-08 00:59:09 | `5D89DC8196E2A416152AFA95B17F4DD8463C9B295B60E70ECBC8F9FD21F552F6` |
| `firmware/build-ui-magiclick-2p5/voice_stick.bin` | 1,908,432 B | 2026-12-08 01:00:32 | `FBADAF6B24BB36244A15A0D0EC8785AA2B49B9B8D16405B7B63E2A6039AB2A13` |
| `desktop/windows/build-msvc/VoiceStick.exe` | 2,185,216 B | 2026-12-08 01:03:29 | `D73FD6CBC3F24E65CF30383070B7C9C96A13687CD601434D32B44F8CF16848FD` |

- Windows `voicestick_windows_tests.exe`：退出码 0。
- `git diff --check`：exit 0（仅有 LF→CRLF 提示）。
- `build-voicestick-c3` 仍因 `firmware/main/main.c:1690` 的 `esp_sleep_wakeup_io_bit2num` 隐式声明失败；这是 HEAD 基线已有问题，不是本次改动引入，C3 未完成链接。

## 设备状态

当前 `Get-PnpDevice` 无 `VID_303A`，BLE 扫描无 `VS-FC30`，设备不在线。固件已构建好，待设备回线后烧录验证：中文 UI / 七状态 / 开机动画与音效 / 确认面板 / BLE 快速重连 / 白屏修复。
