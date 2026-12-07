# 固件实体按键手势设计

- 日期：2026-12-07
- 状态：已实现（2026-12-07）
- 需求来源：m04826（两个实体键都支持长按、双击、三击判定）
- 实现范围：Windows 桌面客户端 + 共享层；不改固件、不改 BLE 协议

## 1. 背景与目标

当前 StickS3 的两个实体键只在 BLE input snapshot 中上报原始按下/松开事件：

- `firmware/main/main.c:1096-1147` 的 `handle_button_event` 负责按键去抖、发送 input snapshot、处理录音触发和无链路配对；
- `desktop/windows/src/voice_stick_coordinator.cc:613-640` 的 `HandleButtonEvent` 对 `secondary` 记录按下时间，松开不足 3000ms 时调用 `HandleSecondaryButtonClick`；
- 目前没有双击、三击或长按手势层。

目标：

1. 两个实体键各自识别单击、双击、三击、长按；
2. 保留现有主键按住说话/点击说话逻辑，不改变录音手感；
3. 侧键单击仍执行原有的取消/恢复行为，但改由手势层确认后执行；
4. 提供设置界面，把每个手势映射到动作；
5. 不修改固件和 BLE 协议，当前 0.6.7 设备即可使用。

## 2. 非目标

- 不实现固件端手势识别；手势判定全部在桌面端完成。
- 不改变固件现有的侧键 3 秒长按开配对窗口行为。
- 不新增 BLE 消息类型或修改协议版本。
- 不在本版接入 macOS/Linux 客户端；共享层保持平台无关，后续可复用。
- 不做按键组合手势（同时按两个键）或自定义手势时序。

## 3. 手势语义

| 手势 | 判定 |
| --- | --- |
| 单击 | 一次按下并松开，且在 250ms 内没有下一次按下 |
| 双击 | 连续两次按下/松开，第二次松开后 250ms 内没有第三次按下 |
| 三击 | 连续三次按下/松开，第三次松开时立即确认 |
| 长按 | 任一按键持续按住达到 800ms，在达到阈值时立即确认；之后松开不再产生单击 |

补充规则：

- 多击窗口从一次松开开始计算，窗口内下一次按下算作连续点击；超过窗口则前一次按单击结算。
- 双击必须在第二次松开后再等满 250ms 才确认；三击不等待，第三次松开立即确认。
- 长按在手未松开时就会触发一次；同一次按下不再产生单击/双击/三击。
- 两个键完全独立；`primary` 和 `secondary` 的点击序列互不影响。
- 多设备独立；每个 `(device_id, button)` 维护自己的计时。
- 设备断开、输入快照丢包（input gap）或重新连接时清除该设备的手势状态和尚未派发的事件。

## 4. 共享层组件

新增 `desktop/shared/button_gesture_detector.h`，header-only、无平台依赖，时间由调用方传入。

```cpp
namespace voicestick {

enum class ButtonGesture {
    kSingleClick,
    kDoubleClick,
    kTripleClick,
    kLongPress,
};

struct ButtonGestureEvent {
    std::string device_id;
    std::string button;
    ButtonGesture gesture = ButtonGesture::kSingleClick;
    std::uint64_t timestamp_ms = 0;
};

class ButtonGestureDetector {
public:
    static constexpr std::uint64_t kMultiClickWindowMs = 250;
    static constexpr std::uint64_t kLongPressMs = 800;

    void Press(const std::string& device_id, const std::string& button, std::uint64_t now_ms);
    void Release(const std::string& device_id, const std::string& button, std::uint64_t now_ms);
    void Poll(std::uint64_t now_ms);
    void ResetDevice(const std::string& device_id);
    void ResetAll();
    std::vector<ButtonGestureEvent> TakeEvents();
};

} // namespace voicestick
```

实现约束：

- 内部状态按 `(device_id, button)` 存储，至少包含：按住标志、按下时间、点击次数、上次松开时间、长按是否已触发。
- 所有公开方法内部加锁，允许 BLE 回调线程和 UI 定时器线程同时调用。
- `TakeEvents()` 原子地取走并清空内部事件队列；事件按产生顺序返回。
- `ResetDevice(device_id)` 同时清除该设备的状态和队列中尚未派发的事件。
- 时间参数使用调用方的单调毫秒时钟，不直接使用设备 `timestamp_ms`；设备时间只用于日志/排序。
- 如果传入时间小于已记录时间，按时钟回退处理：清空该键状态并重新开始。
- `ButtonGestureActionName`、`ButtonGestureActionFromName`、`ButtonGestureActionDisplayName` 如果放在同一个 header 中，必须定义为 `inline`，避免 header-only 的 ODR 问题。

## 5. Windows 集成

### 5.1 事件入口

`desktop/windows/src/voice_stick_coordinator.cc` 的 `HandleButtonEvent`：

- `primary`：保留现有录音触发、`HandleFrontButtonDuringPendingPaste` 和 `HandleCaptureStop` 逻辑；仅在点击说话（`click_to_talk`）模式下把 down/up 送入手势检测器，按住说话模式不参与手势判定，保持原始录音手感。
- `secondary`：删除 `secondary_down_ms_` 的 3000ms 短按判断，改为 down 调 `Press`、up 调 `Release`，单击动作由手势层派发。
- 旧字段 `secondary_down_ms_` 和 `HandleButtonEvent` 中的直接 `HandleSecondaryButtonClick` 调用删除。

### 5.2 时钟与轮询

- `VoiceStickCoordinator` 增加一个可注入的单调毫秒时钟 `std::function<std::uint64_t()> gesture_clock_`；默认使用 `GetTickCount64()`，测试可传入假时钟。
- 新增公开方法 `void PollButtonGestures();`，内部调用 `gesture_detector_.Poll(gesture_clock_())` 并派发事件。
- `desktop/windows/src/win32_app.cc` 新增 `kButtonGestureTimer = 3`，`SetTimer(..., 25, ...)`；`WM_TIMER` 调用 `coordinator_->PollButtonGestures()`。
- BLE 回调调用 `Press`/`Release` 后，如果 `post_to_ui_` 存在，就把 `DispatchButtonGestures()` 投递到 UI 线程；否则直接派发。

### 5.3 动作派发

`VoiceStickCoordinator` 增加：

```cpp
std::function<void(const std::string& device_id, ButtonGestureAction action)>
    on_button_gesture_action;

void DispatchButtonGestures();
void ExecuteButtonGesture(const ButtonGestureEvent& event);
```

`ExecuteButtonGesture` 的执行顺序：

1. 用 `button + "_" + gesture_name` 查 `config_.button_gesture_actions`；找不到或非法值按 `none`。
2. 如果是 `primary` 的 `long_press` 且 `interaction_mode == kHoldToTalk`，只记录日志并忽略动作，避免长按说话时误触。
3. 根据动作执行，见第 6 节。
4. 每次识别和动作都写 `VoiceStickApp.log`：`button gesture VS-xxxx button=primary gesture=double_click action=open_settings`。

### 5.4 状态清理

- `on_input_gap` 中调用 `gesture_detector_.ResetDevice(device_id)`。
- `on_connection_change` 中对已断开的设备调用 `ResetDevice`；连接建立时不重置其他设备。
- 协调器 `Shutdown()` 时调用 `ResetAll()`。

## 6. 动作定义

新增共享枚举：

```cpp
enum class ButtonGestureAction {
    kNone,
    kCancelRestore,
    kRestoreLastInput,
    kOpenSettings,
    kToggleInteractionMode,
};

std::string ButtonGestureActionName(ButtonGestureAction action);
ButtonGestureAction ButtonGestureActionFromName(std::string_view name);
std::string ButtonGestureActionDisplayName(ButtonGestureAction action);
```

| 动作 | 名称/配置值 | 行为 |
| --- | --- | --- |
| None | `none` | 不执行任何操作 |
| Cancel / Restore | `cancel_restore` | 调用现有 `HandleSecondaryButtonClick(device_id)`：取消活动的字幕/待确认草稿；空闲时恢复上一次输入 |
| Restore Last Input | `restore_last_input` | 调用 `RestoreLastInputConfirmation(device_id)`；当前状态不允许恢复时忽略 |
| Open Settings | `open_settings` | 通过 `on_button_gesture_action` 回调到 `Win32App::ShowSettings()` |
| Toggle Interaction Mode | `toggle_interaction_mode` | 通过回调切换按住说话/点击说话，更新配置并刷新托盘菜单 |

`Cancel / Restore` 的语义必须与现有侧键单击一致，不能另写一套取消逻辑。

## 7. 配置与设置界面

### 7.1 AppConfig

`desktop/windows/src/app_config.h` 的 `AppConfig` 增加：

```cpp
std::map<std::string, ButtonGestureAction> button_gesture_actions;
```

键固定为以下 8 个：

```text
primary_single, primary_double, primary_triple, primary_long,
secondary_single, secondary_double, secondary_triple, secondary_long
```

默认值只在 `AppConfig::Defaults()` 中设置：

- `secondary_single = kCancelRestore`
- 其他 7 个键 = `kNone`

配置文件使用 TOML 表：

```toml
[button_gestures]
primary_single = "none"
primary_double = "none"
primary_triple = "none"
primary_long = "none"
secondary_single = "cancel_restore"
secondary_double = "none"
secondary_triple = "none"
secondary_long = "none"
```

`AppConfig::Load()` 读取 `[button_gestures]`，缺失键保持默认；`AppConfig::Save()` 总是写出完整 8 个键。非法名称回退 `kNone`。

### 7.2 Settings 对话框

- `desktop/windows/src/settings_dialog.h/.cc` 增加 `Button Gestures...` 按钮，ID `2016`，放在 Open Config Folder 旁边。
- `ButtonGestureDialog` 实际实现也放在 `desktop/windows/src/settings_dialog.h/.cc`（没有单独新增 `button_gesture_dialog.*`，因此 `CMakeLists.txt` 无需加新源文件）；构造函数接收 `HINSTANCE`、父窗口和 `ButtonGestureConfig`，保存时通过 `on_saved` 回调把新配置写回父对话框的 `config_`。
- 对话框尺寸 660×270 逻辑像素，两列（Primary button (front) / Secondary button (side)）× 四行（Single click / Double click / Triple click / Long press），共 8 个 ComboBox。
- 每个 ComboBox 选项为 `None`、`Cancel / Restore`、`Restore Last Input`、`Open Settings`、`Toggle Interaction Mode`。
- 底部 `Save` / `Cancel`；`Save` 写回 8 个键、关闭对话框，并在父设置对话框点 Save 时随 `AppConfig::Save()` 一起写入 `config.toml`。

## 8. 错误处理与边界

- 手势检测器收到未知按键名：仍然按 `(device, button)` 独立处理，不崩溃；动作映射查不到则 None。
- 设备只发 up 没有 down：忽略。
- 设备只发 down 没有 up：达到 800ms 时仍触发长按；断连/input gap 时清除，不留下永久按住状态。
- 多击窗口内丢包：`on_input_gap` 清空该设备状态，避免把下一段按键误判成双击/三击。
- 配置值非法：`ButtonGestureActionFromName` 返回 `kNone`，不影响客户端启动。
- 动作执行失败：`RestoreLastInputConfirmation` 返回 false 时只记日志；`open_settings`/`toggle_interaction_mode` 回调为空时忽略。

## 9. 测试

### 9.1 共享层单测

新增 `desktop/shared/tests/button_gesture_detector_test.h`，加入 Windows 测试 runner `desktop/windows/tests/core_tests.cc`：

1. 单击在 250ms 窗口结束前不发事件，窗口到点后发一次 `kSingleClick`。
2. 双击在第二次松开后 250ms 只发一次 `kDoubleClick`，不发单击。
3. 三击在第三次松开时立即发 `kTripleClick`，不再等 250ms。
4. 第一次点击 250ms 后再按，算新的单击，不是双击。
5. 按住 800ms 时发一次 `kLongPress`，松开不再发单击；800ms 前松开按单击处理。
6. 两个键、两个设备互不影响。
7. `ResetDevice()` 后，之前未结算的单击/双击不派发。
8. 时间回退时清空该键状态。

### 9.2 Windows 协调器测试

在 `desktop/windows/tests/core_tests.cc` 增加/调整：

1. `TestCoordinatorSecondaryCancelsFinalizing` 改用手势时钟：松开后推进 250ms，确认调用了取消；250ms 前不取消。
2. 新增双击测试：给 `secondary_double` 配置 `restore_last_input`，两次点击后推进窗口，验证触发恢复。
3. 新增三击测试：第三次松开立即触发，不依赖额外定时器。
4. 新增长按测试：按住 800ms 触发一次；按住说话模式下 primary long 被抑制；点击说话模式下执行映射动作。
5. 新增 input gap/断开测试：未结算的单击不触发，后续按键重新从单击开始。
6. 保留现有主键录音、摇晃删除、待确认等测试全部通过。

### 9.3 手工验证

在 StickS3 0.6.7 真机上：

- 单击、双击、三击侧键，检查 `VoiceStickApp.log` 中 `button gesture` 行的 gesture 和 action；
- 长按主键/侧键 800ms，确认长按事件；
- 断开设备后重新连接，确认没有残留手势；
- 在 Settings -> Button Gestures 中修改映射并保存，重启客户端后仍生效。

## 10. 文件清单

新增：

- `desktop/shared/button_gesture_detector.h`
- `desktop/shared/tests/button_gesture_detector_test.h`

实际实现把 `ButtonGestureDialog` 放在 `desktop/windows/src/settings_dialog.h/.cc`，未新增独立的 `button_gesture_dialog.*`。

修改：

- `desktop/windows/src/voice_stick_coordinator.h`
- `desktop/windows/src/voice_stick_coordinator.cc`
- `desktop/windows/src/app_config.h`
- `desktop/windows/src/app_config.cc`
- `desktop/windows/src/settings_dialog.h`
- `desktop/windows/src/settings_dialog.cc`
- `desktop/windows/src/win32_app.cc`
- `desktop/windows/CMakeLists.txt`
- `desktop/windows/tests/core_tests.cc`
- `README.md`、`README_ZH.md`、`desktop/windows/README.md`、`docs/protocol.md` 的按键说明

## 11. 兼容性与风险

- 不改固件和协议，0.6.7 及以后固件可用；0.5.0 以上具备 input snapshot 的固件均可。
- 侧键单击从“松开立即取消”变为“松开后等 250ms 确认”，这是支持双击/三击的必要代价；默认行为内容不变。
- 侧键 3 秒长按仍会触发固件配对窗口；如果用户把手势长按映射到动作，800ms 时动作会先执行，3 秒时固件再开配对。默认长按为 None，避免误触。
- 时间使用主机单调时钟，BLE 传输抖动可能给长按阈值带来几十毫秒误差；对 800ms 阈值可接受。
- 手势动作是附加行为；主键单击/按住说话仍由固件和现有协调器逻辑处理，不能被手势层完全拦截。

## 12. 验收标准

1. 两个实体键均能稳定识别单击、双击、三击、长按，日志中的 gesture 正确。
2. 默认配置下侧键单击仍取消当前字幕/待确认草稿，空闲时恢复上次输入；其他手势默认无动作。
3. Settings 中可修改 8 个手势映射并保存到 `config.toml`，重启后生效。
4. 主键按住说话模式下的录音手感不因手势层改变；点击说话模式的录音行为也不变。
5. 断连、input gap、快速连按、只发单边事件均不会卡住或误触发。
6. Windows Debug 测试和 Release 构建通过；StickS3 真机手工验证通过。

## 13. 开放问题

无。
