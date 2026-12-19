# 按键设置系统化方案

> 实施状态（2026-12-15）：已实施客户端主干 —— `ButtonContext`（normal / confirmation）、`ResolveButtonGesture()` 单一解析、schema v2 迁移、完整 2×4 按键矩阵 UI、固件原始手势上报 + `mouse.mode` / `wheel.mode` / `audio.capture_toggle` RPC action。鼠标/滚轮/Agent 提醒属于系统固定语境，仍由固件侧只读表实现。

## 1. 现状：三层规则各说各的

| 层 | 现在的行为 | 问题 |
| --- | --- | --- |
| 固件 `handle_button_gesture()` | 主键三击直接切鼠标模式；主键长按进入/退出滚轮模式；主键单击在录音 trigger 时直接 toggle capture；鼠标模式里主键/侧键全部重定义 | 很多动作不走 `button_gesture` 配置，直接 return；客户端永远收不到这些事件 |
| 客户端 `HandleButtonGesture()` | 主键 single 永远自己处理/return；`primary_double == none` 时变成取消/恢复；主键 long 也特判取消/恢复 | 与固件重复、顺序依赖；`none` 不是“无动作”而是“特殊动作” |
| 设置界面 | 只显示/可改 secondary_single / secondary_double / secondary_long + tilt；主键 4 项写“固定”；文案把主键 long 说成“取消/恢复”，实际固件把它拿去进滚轮模式；主键 double 只说“鼠标模式左键双击”，漏了普通模式的取消/恢复 | 用户看到的不是实际行为；`primary_single/primary_triple` 是 config 里的死字段 |
| `interaction_mode` | config 有 hold_to_talk / click_to_talk，但 WinUI 设置没有入口；固件只保存 `trigger_mode`，`AUDIO_TRIGGER_BUTTON_HOLD` 在 `handle_button_gesture` 里没有任何分支 | hold_to_talk 实际不可用；只能靠 `toggle_interaction_mode` 盲切，没有当前状态显示 |
| tilt enabled | 只由客户端 `HandleTiltGesture` 看 `tilt_gestures.enabled` 过滤；固件无条件采样并显示刻度 | 关掉“启用姿态控制”后屏幕仍出现刻度；设置与固件不同步 |
| 旋钮映射 | 右倾发 right，回退自动发 left（left=恢复），把左右方向配置当“一对互为反向的动作” | 如果用户把 left/right 设成独立非配对动作，回退会触发意外动作；UI 没说明这是一对旋钮 |

另外 `button_gesture_detector.h` 的默认值与 `config.toml` 的实际值/设置对话框的默认值也不一致（如 secondary_single 默认 kCancelRestore，配置文件是 focus_next_input）。

## 2. 目标模型：一张表 + 一个路由器 + 一份 schema

### 2.1 单一真相（Single Source of Truth）

`desktop/shared/button_contract.h`（C++ 头，同时给 firmware 镜像）定义一枚枚举：

```
ButtonId      = primary | secondary
Gesture       = single | double | triple | long_start | long_up
InputContext  = normal | recording | confirmation | agent_alert | mouse | wheel
Action        = none | record_toggle | record_hold | confirm | cancel
              | restore_last_input | open_settings | toggle_input_mode
              | focus_next_input | switch_task | task_next | task_prev
              | toggle_mouse_mode | wheel_mode_hold
```

每个 `(context, button, gesture)` 有且只有一个 action，由 `ButtonRouter::Resolve(context,event)` 返回；
执行端只看结果，不再各自理解“主键三击”或“长按”是什么意思。

### 2.2 状态优先级（从上到下，命中即停止，不再 fall-through）

1. `agent_alert`：主键 single = 打开提醒；其他忽略
2. `confirmation`：主键 single = confirm；double/long = cancel；侧键 single = cancel
3. `mouse`：系统固定表（左键双击、右键、拖拽、滚轮）
4. `wheel`：仅主键 long_up = 退出；中途忽略其他
5. `recording`：录音开始/停止
6. `normal`：用户按钮映射表

**关键约束**：一个事件只经过一个路由器；固件不再在发 `button.gesture` 前抢做 semantic action。
确实必须固件本地做的低延迟动作（录音 start/stop）只能以“内置 action”的形式占一行，并在事件里返回
`handled=true`，客户端不得二次执行。

### 2.3 统一后的默认表（全量可配置，固定系统行为单独标）

| context | primary single | primary double | primary triple | primary long |
|---|---|---|---|---|
| normal | record_toggle | cancel_restore | toggle_mouse_mode | wheel_mode_hold |
| confirmation | confirm | cancel | — | cancel |

secondary normal: single=focus_next_input, double=none, triple=none, long=switch_task（按住期间允许倾斜旋钮）。
mouse / wheel 两个 context 整表为系统固定、UI 只读显示。

### 2.4 配置 schema v2

```
[button]
schema_version = 2

[button_gestures]
primary_single   = record_toggle
primary_double   = cancel_restore
primary_triple   = toggle_mouse_mode
primary_long     = wheel_mode_hold
secondary_single = focus_next_input
secondary_double = none
secondary_triple = none
secondary_long   = switch_task

[tilt_gestures]
enabled = true
left  = task_prev
right = task_next
forward = none
back = none
```

规则：

- `none` 只代表无动作，不再有“none 就走特殊分支”。
- 消灭死字段：能配置的字段必须真的参与 Resolve；不能配置的固定行为不进 config。
- `interaction_mode` 不再作为隐蔽的全局状态，变成 primary 的默认绑定（或显式 `talk_mode` 一项），只有一个入口。
- tilt 的 left/right 改为“旋钮正转/反转”一对 action，或明确写“回退使用对侧动作”；`enabled=false` 必须让固件也不显示刻度（下发配置或 RPC）。
- 旧 `config.toml` 迁移：读到旧 `interaction_mode=hold_to_talk` 给一次性提示并按新 primary 绑定解释；旧 dead 字段忽略并写回 v2。

## 3. 设置 UI 应该长什么样

一个“按键”页，不再靠脚注解释：

|  | 单击 | 双击 | 三击 | 长按 |
|---|---|---|---|---|
| 主键（正面） | [下拉] | [下拉] | [下拉] | [下拉] |
| 侧键 | [下拉] | [下拉] | [下拉] | [下拉] |

- 每格下拉选项直接来自同一个 `Action` 枚举；灰掉的是系统 context 固定项。
- 下方额外两块：
  - “模式”：鼠标模式 / 滚轮模式 的固定按键表只读展示；
  - “按住侧键倾斜”：三档刻度示意 + 左/右/前/后 action。
- 显示当前生效的 `input mode`（单击切换 / 按住说话）和“恢复默认”。
- 保存后发一次“config 生效回执”，并回读校验（避免只改 UI、固件不认）。

## 4. 实施顺序（建议）

1. **先冻结现状矩阵并补测试**：每条 `(button,gesture,context)->实际结果` 写成表驱动单测，确保重构不回归。
2. **抽出 `ButtonRouter` + 共享枚举**（client 先行），把 `HandleButtonGesture` / `HandleButtonEvent` / `on_button_gesture_action` 合并为唯一入口。
3. **固件减责**：`handle_button_gesture` 只发原始 gesture + 一个 `handled` 标志；把 mouse/wheel/record 的判定挪进路由表（硬件本地录音保留为内置 action）。
4. **schema v2 + migrator + UI 矩阵**，旧字段读入时迁移。
5. **清理死字段/文档/README 的旧描述**，补 E2E：主键单击、双击、三击、长按、侧键各手势 + 确认态 + Agent 提醒态。

## 5. 验收标准

- 同一个 `(context,button,gesture)` 只能找到一个 owner，日志只出现一次 `button route: ... -> action`。
- 设置页显示的每一格 = 实际行为；`none` 真的什么都不做。
- `interaction_mode` 在设置里看得见、改得动、状态可显示。
- tilt enabled=false 时固件不显示刻度。
- 全量单测覆盖 2 buttons × 4 gestures × 6 contexts。

（调研依据：firmware/main/main.c 的 handle_button_gesture()/init_buttons()，desktop/windows/src/voice_stick_coordinator.cc 的 HandleButtonGesture()/HandleButtonEvent()，desktop/shared/button_gesture_detector.h，desktop/windows-winui/VoiceStick.Settings/GestureSettings.cs）

## 6. 实施落点（2026-12-15）

- `desktop/shared/button_routing.h`：`ButtonContext::kNormal / kConfirmation` + `ResolveButtonGesture()`。
- `desktop/shared/button_gesture_detector.h`：新 action（record_toggle / confirm_paste / dismiss_confirmation / toggle_mouse_mode / wheel_mode）与 v2 默认表；`none` 不再有隐藏语义。
- `voice_stick_coordinator.cc::DispatchButtonGesture()`：唯一路由入口，confirmation 上下文固定，normal 读 `button_gestures`。
- `app_config.cc`：`button_schema_version = 2`，旧 `primary_*=none` 一次迁移。
- `GestureEditorContent.cs` + 旧 Win32 ButtonGestureDialog：完整 2×4 矩阵，8 格都可改。
- 固件 `handle_button_gesture`：普通模式只发原始 `button.gesture`，三击/长按/单击的语义均回到客户端；新增 `audio.capture_toggle` RPC。
