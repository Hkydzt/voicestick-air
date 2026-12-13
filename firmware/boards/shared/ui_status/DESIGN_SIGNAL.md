# VoiceStick 固件 UI · 方向 B「信号仪表」设计规范

状态：已选定，作为 `firmware/boards/shared/ui_status` 的实现基准。
参考：`design/ui-preview/index.html` 的方向 B 卡片与 `states-contact-sheet.png`。

## 1. 设计意图

一块安静的小仪表。黑底、荧光绿、同心圆环像一台在待命的接收机；所有信息按"信号强度"组织，而不是按"聊天头像"组织。用户拿起设备时，先看到的是一个正在呼吸的准星，然后才看到文字。

关键词：克制、精密、低照度、单手可读。不做拟人角色、不做插画、不用彩色渐变。

## 2. 颜色

| Token | 值 | 用途 |
| --- | --- | --- |
| `bg` | `#0a0d0c` | 常态背景 |
| `bg-boot` | `#050706` | 开机背景 |
| `panel` | `#101510` | 确认面板底 |
| `green` | `#d3ff70` | 主色、环、核心、进度 |
| `green-line` | `rgba(211,255,112,0.16)` | 顶栏分隔线 |
| `green-faint` | `rgba(211,255,112,0.09)` | 十字准线 |
| `text` | `#eff5e6` | 主文字 |
| `muted` | `#7f8a75` | 次级说明 |
| `dim` | `#6d7865` | 弱化文字 |
| `error` | `#ff6a4d` | 错误态 |

## 3. 字体

- 状态字：Barlow Condensed SemiBold（OFL），24 px；长状态用 20 px；所有状态转大写。
- 开机标记 `VS`：Barlow Condensed ExtraBold 56 px。
- 顶栏、计时、提示：Barlow Condensed SemiBold 12 px；小屏用 12 px。
- 字距：状态字 0.01em（实机按 0–0.5 px 处理）；提示字 1–2 px；开机 `VOICE / SIGNAL` 固定 2 px。
- 自定义字体已生成到 `fonts/ui_font_barlow_{12,20,24,56}.c`，不依赖 Montserrat 字号配置。中文等非 Latin 字符回退到现有 Montserrat 10（如后续需要中文，再单独加 CJK 字库）。

## 4. 135×240 布局（主布局）

画布安全边距 8 px。

```
┌────────────────────────────┐ 0
│ ● VS-FC30        ▮▮▮ 76%  │ 顶栏 h=22
├────────────────────────────┤ 22
│                            │
│        ╭────────╮          │
│       │  ╭──╮   │         │ 轨道区
│       │  │ ● │   │         │ 外环 Ø104，中心 (67, 112)
│       │  ╰──╯   │         │ 中环 Ø70（虚线，旋转）
│        ╰────────╯          │ 内环 Ø36
│                            │
│           READY            │ 状态 24px，y≈168
│      HOLD MAIN TO SPEAK    │ 提示 12px，底部 y≈216
└────────────────────────────┘ 240
```

- 顶栏：左侧 4 px BLE 点，设备名；右侧电池壳 16×8 + 百分比。底部 1 px `green-line`。
- 轨道：外环实线 1 px（22% 绿），中环由 28 个 2×2 px 点组成并缓慢旋转（18 s），内环实线 1 px（12% 绿）。两条 1 px 十字准线贯穿外环。中心核心 7 px，带 10 px 绿色柔光，2.8 s 呼吸。
- 状态字在轨道下方居中；说明在底部居中，超出省略。
- 记录态：17 根 2 px 宽波形条覆盖在轨道中心，550 ms 上下起伏；状态 `LISTENING`；计时 `00:04` 置于状态与说明之间；说明 `RELEASE TO SEND`。
- 配对态：状态 `PAIRING`（20 px），下方设备名 + `/ BLE`，说明 `SELECT ON DESKTOP`。
- 处理态：状态 `PROCESSING`（20 px），说明 `ASR / EDGE`。
- 确认态：不显示轨道。`108×78` 面板，1 px 绿边框 35%，内边距 8 px；顶部 `DRAFT / CONFIRM` 8 px，正文 12 px 两行，底部 5 段 2 px 进度条；下方状态 `CONFIRM`（20 px），说明分两行 `MAIN = PASTE` / `SIDE = CANCEL`。
- 错误态：轨道保留，核心变 `error` 色；状态 `NO SIGNAL`（20 px）；说明 `ERR / TRY AGAIN`，错误正文优先显示在状态下方；不播放循环音。
- 休眠/变暗：保留 READY 轨道，亮度和对比度降低，停止波形和旋转动画。

## 5. 128×128 布局（紧凑布局）

- 顶栏 h=16，只保留 BLE 点、设备名和电量百分比，电池图标可缩到 14×7。
- 轨道外径 74，中心 (64, 54)；内环 26、中环 50。省略十字准线。
- 状态字 20 px，y≈88；说明 12 px 底部；记录态计时并入说明行（`00:04 / RELEASE`）。
- 确认面板 108×50，y=8；正文最多 2 行；状态 20 px y=64；说明 12 px 分两行显示。
- 开机：`VS` 使用 56 px 字体，整体从 92% 缩放到 100%，线宽 90 px，副标题自动换行。

## 6. 状态映射

| 现有 API / 场景 | UI 场景 | 主状态文字 | 说明 |
| --- | --- | --- | --- |
| `ui_status_init`（冷启动） | BOOT | 开机动画 | — |
| `ui_status_set_advertising` | PAIRING | DISCONNECTED 或 PAIRING | PRESS MAIN TO PAIR |
| `ui_status_set_pairing(name)` | PAIRING | PAIRING | `{name} / BLE` + SELECT ON DESKTOP |
| `ui_status_set_idle` | READY | READY | `s_idle_hint_text`（HOLD MAIN TO SPEAK） |
| `ui_status_set_idle_dimmed(true)` | RESTING | READY（暗） | 停止旋转/波形 |
| `ui_status_set_recording` | LISTENING | LISTENING | 计时 + RELEASE TO SEND |
| `ui_status_set_partial_text` | PROCESSING | PROCESSING | ASR / EDGE + 正文 |
| `ui_status_set_output(icon=thinking)` | PROCESSING | `title` | `text` |
| `ui_status_set_output(icon=error)` | ERROR | NO SIGNAL | `text` |
| `ui_status_set_output(icon=ready)` | READY | `title` | `text` |
| `ui_status_set_output(icon=none)` | READY | `title` | 无轨道，仅文字 |
| `ui_status_set_output(title="Confirm")` | CONFIRM | CONFIRM | 面板 + `text` + MAIN = PASTE / SIDE = CANCEL |
| `ui_status_set_ota_progress` | PROCESSING | UPDATING | 百分比 |
| `ui_status_set_ota_rebooting` | PROCESSING | REBOOTING | FIRMWARE UPDATED |
| `ui_status_set_error(msg)` | ERROR | NO SIGNAL | `msg` |

## 7. 动效

| 对象 | 动画 | 时长/曲线 |
| --- | --- | --- |
| 中心核心 | 透明度 55%→100%，柔光 8→14 px | 2800 ms，ease-in-out，往返 |
| 中环点阵 | 0→360°，线性 | 18000 ms，无限循环 |
| 外环（配对/处理） | 360°→0°，线性 | 25000 ms，无限循环 |
| 波形条 | 高度 3→18 px（±3 px 错峰），透明度 70%→100% | 550 ms，ease-in-out，alternate |
| 状态切换 | 状态字透明度 0→100%，y 2 px→0 | 180 ms，ease-out |
| 确认面板 | 边框透明度 0→35%，面板整体 0→100% | 220 ms，ease-out |
| 错误核心 | 透明度 55%→100% | 1200 ms，往返（可选） |
| 开机 | 见下节 | 2800 ms，cubic-bezier(.2,.8,.2,1) |

## 8. 开机动画（2.8 s）

0 ms：全屏 `bg-boot`，扫描线从 y=0 出现。

0–450 ms：1 px 扫描线从顶部扫到屏幕 45%，透明度 0→60%。

120–800 ms：中央 2 px 绿线宽度 0→118 px（小屏 90 px），ease-out。

220–1050 ms：`VS` 从 92% 缩放、透明度 0→100%，字号 56 px，颜色 `text`。

650–1200 ms：`VOICE / SIGNAL` 12 px，荧光绿，字距固定 2 px，透明度 0→100%。

850–1350 ms：`A SMALL MACHINE FOR SPEAKING` 12 px，弱化色，自动换行两行，透明度 0→100%。

1350–2500 ms：保持，扫描线继续向下移动至 100% 并淡出。

2500–2800 ms：整层透明度 100%→0，露出底层当前场景（通常是 PAIRING）。

音效（`audio_feedback_play_boot`）：与动画同时开始，时长 2.60 s；110 Hz 低音渐入 + 220 Hz 泛音，550 ms 处 660 Hz 双短脉冲，尾部 110 Hz 衰减。所有增益在软件内限幅，避免小喇叭破音。

## 9. LVGL 实现约定

- 纯 LVGL 对象绘制，不依赖 PNG/ARGB 猫图；`ui_status_icons.*` 与猫图资产从构建中移除（文件可保留作历史，不参与编译）。
- 所有尺寸从 `board_lcd_config().width/height` 推导；`s_compact = height < 180`。
- 所有动画使用 `lv_anim_t`，持有动画句柄，在场景切换时 `lv_anim_delete` 停止；动画回调只改样式，不重建对象。
- UI 更新统一走 `set_scene()` 和 `s_lvgl_lock`；动画回调在 LVGL task 内执行，不额外加锁。
- 开机层使用 `lv_timer` 在 2800 ms 后隐藏并渲染当前场景；若启动期间收到 ERROR，允许提前结束开机层。
- 保留现有全部公开 API 行为，特别是 `ui_status_set_battery`、`ui_status_prepare_deep_sleep`、`ui_status_set_output` 的 icon 映射。
- 无显示板（voicestick_c3）不参与此组件构建。

## 10. 验收

1. StickS3 135×240 冷启动能看到完整 2.6 s 动画和 2.6 s 开机音，动画结束后保留约 0.9 s 静止画面；开机音不早于动画、不晚于 150 ms。
2. 7 个状态切换无残留动画；从 LISTENING 切到 PROCESSING 时波形立即停止。
3. 圆环点阵旋转、核心呼吸、波形条错峰肉眼可辨；CPU/帧率无明显掉帧（LVGL 任务不阻塞 BLE）。
4. 确认态显示 DRAFT / CONFIRM、5 段进度条与操作提示。
5. 128×128 上状态文字不截断，面板不溢出。
6. 编译无警告；`ui_status` 不依赖猫图资产；固件体积增量在可接受范围（自定义字体约 80 KB）。
