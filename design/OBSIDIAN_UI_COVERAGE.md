# Obsidian UI — 全场景覆盖矩阵

视觉稿：
- 主界面 8 屏：[obsidian-ui-v2-sheet.png](../ui-mockups/obsidian-ui-v2-sheet.png)
- 状态变体 11 屏：[obsidian-ui-variants-sheet.png](../ui-mockups/obsidian-ui-variants-sheet.png)

固件实际 `ui_scene_t` 为：BOOT / IDLE / PAIRING / RECORDING / TRANSCRIBING / ERROR / NONE / CONFIRM / MOUSE。
下表逐项映射，并补上同一场景下的子状态（校准、倒计时、粘贴失败、OTA、低电量等）。

| # | 场景 / 子状态 | 固件来源 | 设计屏 | 状态 |
| --- | --- | --- | --- | --- |
| 1 | 开机 / 启动动画 | `UI_SCENE_BOOT`, `ui_status_start_boot_animation` | 变体 01 BOOT（说明页；沿用现有 logo，不重新设计） | ✅ |
| 2 | 空闲 / 待命 | `UI_SCENE_IDLE`, `ui_status_set_idle` | V2 01 待机 | ✅ |
| 3 | 未连接 / 广播 | `ui_status_set_advertising` → PAIRING | 变体 02 未连接 | ✅ |
| 4 | 配对中 / 等待桌面端选择 | `ui_status_set_pairing` → PAIRING | 变体 03 配对模式 | ✅ |
| 5 | 录音 / 聆听 | `UI_SCENE_RECORDING`, `ui_status_set_recording` | V2 02 聆听 | ✅ |
| 6 | 识别 / 转写 | `UI_SCENE_TRANSCRIBING`, `ui_status_set_partial_text` | V2 03 识别 | ✅ |
| 7 | 润色中 | TRANSCRIBING，标题为“润色中” | 变体 04 润色中 | ✅（需按标题分流） |
| 8 | 确认 / 手动草稿 | `UI_SCENE_CONFIRM`, `ui_status_set_output("Confirm")` | V2 04 确认 | ✅ |
| 9 | 确认倒计时 | CONFIRM + countdown | 变体 05 确认 · 3s | ✅ |
| 10 | 粘贴失败 / 草稿保留 | `ShowConfirmationPasteFailure` | 变体 06 粘贴失败 | ✅ |
| 11 | 连接/ASR 错误 | `UI_SCENE_ERROR`, `ui_status_set_error` | V2 07 错误 | ✅ |
| 12 | 鼠标模式 | `UI_SCENE_MOUSE`, `ui_status_set_mouse_mode` | V2 05 鼠标模式 | ✅ |
| 13 | 鼠标校准中 | `ui_status_set_mouse_calibrating(true)` | 变体 10 鼠标校准 | ✅ |
| 14 | 滚轮模式（校准中/就绪） | 当前为 IDLE hint；设计建议独立状态 | V2 06 滚轮 / 变体 11 滚轮校准 | ✅（需新增 wheel UI state） |
| 15 | 固件更新中 | TRANSCRIBING，标题“更新中” | 变体 07 OTA 更新 | ✅（进度按标题分流） |
| 16 | 固件重启中 | TRANSCRIBING，标题“重启中” | 变体 08 重启 | ✅ |
| 17 | 外部/自定义显示 | `UI_SCENE_NONE`, `ui_status_set_output(icon=none)` | 变体 09 外部显示 | ✅ |
| 18 | 低电量 / 充电 | `ui_status_set_battery` + battery warning | V2 08 低电量 | ✅ |
| 19 | 熄屏 / 深睡 | `ui_status_set_screen_asleep` / deep sleep | 黑屏（无 UI） | ✅ |
| 20 | 变暗 | `ui_status_set_idle_dimmed` | 同一屏幕，降低背光 | ✅ |
| 21 | 充电中/满电 | 顶栏电池 + charge 标记 | 顶栏状态（所有屏） | ✅ |

## 结论
- 覆盖固件所有 **9 个 ui_scene_t**；
- 额外覆盖 12 个实际子状态（校准、倒计时、粘贴失败、OTA、低电量等）；
- 主视觉 8 屏 + 变体 11 屏，共 **19 张独立视觉稿**（部分状态共用组件）；
- 目前没有“未设计”的可显示状态。

## 实现时需要新增/调整的固件 UI 分支
1. **Wheel mode**：新增 `UI_SCENE_WHEEL`（或 IDLE 子态），区分“校准中/就绪”；
2. **Transcribing 标题分流**：标题为“润色中/更新中/重启中”时走不同布局；
3. **Confirm paste-failure**：传入 `retrying` 标记以显示“在此粘贴”；
4. **Battery low**：低电量阈值触发独立警告态（当前仅顶栏百分比）；
5. **Boot**：用现有开机 logo 动画，不复用状态栏。
