# VoiceStick 固件 UI 设计文档

> 方向 A「宋体典雅 / Signal Instrument 中文版」
> 版本：2026-12 · 适用屏幕：StickS3 135×240、Magiclick 2P5 128×128
> 设计预览：`design/ui-preview/chinese/zh-a-sheet.png`、`zh-a-compact.png`、`zh-a-motion-sheet.png`
> 预览脚本：`design/ui-preview/render_chinese_ui.py`
> 实现参考：`firmware/boards/shared/ui_status/ui_status.c`、`firmware/boards/shared/ui_status/ui_fonts.h`
> 说明：本文是方向 A 的设计基准。预览图是 4 倍超采样绘制稿，不是实机截图；固件实现可能继续调整，实机验收前以本文 token 和 `ui_status.c` 的 `create_*` 常量为准。

## 1. 设计方向

**宋体典雅（Signal Instrument 中文版）**：一块安静、精密、低照度的小仪器。黑底像关机后的玻璃，荧光绿只留给信号和可操作的部分；状态用宋体，辅助信息用细黑，数字和开机标记用 Barlow Condensed。它不是「Barlow 英文仪表盘」的中文翻译，而是为中文重新排版的一套界面。

关键词：克制、精密、低照度、单手可读。

明确不做：

- 不用 Barlow Condensed 排中文状态字；
- 不用拟人角色、插画、彩色渐变、复杂投影；
- 不做循环音效，不用位图图标代替几何图形；
- 不在 135×240 或 128×128 上堆叠超过两层的文字信息。

方向 A 与旧方向 B 的关系：旧 B「信号仪表」的几何骨架（同心圆、点阵、核心、黑绿配色）保留；A 把英文大写状态字换成中文宋体，把提示文案换成中文细黑，并重新规定了中文字体子集、字距、行高和确认面板排版。`design/ui-preview/chinese/zh-b-sheet*.png` 与 `zh-compare.png` 是历史对照，不删除、不再更新。

## 2. 颜色 Token

| Token | 值 | LVGL 写法 | 用途 |
| --- | --- | --- | --- |
| `bg` | `#0a0d0c` | `COLOR_BG` | 常态背景 |
| `bg-boot` | `#050706` | `COLOR_BOOT` | 开机背景 |
| `panel` | `#101510` | `COLOR_PANEL` | 确认面板底 |
| `green` | `#d3ff70` | `COLOR_GREEN` | 主色、环、核心、进度条、电量 |
| `green-line` | `rgba(211,255,112,0.16)` | `LV_OPA_20` 绿 | 顶栏 1 px 分隔线 |
| `green-faint` | `rgba(211,255,112,0.09)` | `LV_OPA_18` 绿 | 十字准线（仅大屏） |
| `text` | `#eff5e6` | `COLOR_TEXT` | 主文字、状态字 |
| `muted` | `#7f8a75` | `COLOR_MUTED` | 提示、副文案、面板 header |
| `dim` | `#6d7865` | `COLOR_DIM` | 开机副标题、弱化文字 |
| `error` | `#ff6a4d` | `COLOR_ERROR` | 无信号状态字、错误核心 |

使用规则：

- 绿色只用于「信号、可操作、当前值」：环、核心、进度、电量、计时、开机线。
- 正文永远是 `text`，提示永远是 `muted`，不要在正文上使用绿色。
- 错误态只把核心和状态字改为 `error`，背景、环、提示仍保持原色，避免整屏变红。
- 面板底色 `panel` 与背景只差 6 个灰阶，靠 1 px 绿色描边（不透明度 90/255）区分，不靠阴影。

## 3. 字体系统

### 3.1 字体分工

| 用途 | 字体 | 字号 | 颜色 | 说明 |
| --- | --- | --- | --- | --- |
| 状态字（待命/配对/聆听/转写/请确认/无信号） | Noto Serif SC Regular | 24 px | `text` / `error` | 中文宋体，2–3 px 字距；状态字最多 4 个汉字 |
| 提示、副文案、计时说明 | Noto Sans SC Regular | 10 px | `muted` | 细黑；行高约 14 px；最多 2 行 |
| 确认面板 header | Noto Sans SC Regular | 9 px | `muted` | 「草稿 / 确认」单独一行 |
| 确认面板正文 | Noto Sans SC Regular | 9 px | `text` | 最多 2 行，从 header 下方开始，绝不再垂直居中 |
| 顶栏设备名、电量、计时数字 | Barlow Condensed SemiBold | 12 px | `text` / `muted` / `green` | 只用于 Latin 与数字，不承担中文 |
| 开机 `VS` | Barlow Condensed ExtraBold | 56 px | `text` | 几何标记，不是状态字 |
| 开机「声 音 / 信 号」 | Noto Serif SC Regular | 12 px | `green` | 中文版开机名称，字距 1 px |
| 开机「让声音成为文字」 | Noto Sans SC Regular | 10 px | `dim` | 中文版副标题 |

### 3.2 字体子集与生成

C 字体文件全部由脚本生成，不手改：

```text
firmware/boards/shared/ui_status/fonts/
  ui_charset.txt          # 唯一字符清单（UTF-8，无 BOM）
  build_fonts.ps1         # 生成脚本
  ui_font_serif_24.c      # 状态字
  ui_font_serif_12.c      # 开机名称「声 音 / 信 号」
  ui_font_sans_10.c       # 提示 / 副文案 / 开机副标题
  ui_font_sans_9.c        # 确认面板 header + 正文
  ui_font_barlow_12.c     # 顶栏 / 电量 / 计时
  ui_font_barlow_56.c     # 开机 VS
```

子集规则：

- 每个字体都包含 ASCII `0x20–0x7F` 和 `ui_charset.txt` 中出现的全部非空白字符；
- 使用 `lv_font_conv 1.5.x`，4 bpp 抗锯齿，LVGL 9 格式；
- 当前生成文件体积：`ui_font_serif_24.c` 约 165 KB、`ui_font_serif_12.c` 约 79 KB、`ui_font_sans_10.c` 约 74 KB、`ui_font_sans_9.c` 约 69 KB、`ui_font_barlow_12.c` 约 30 KB、`ui_font_barlow_56.c` 约 7 KB（源码体积，链接后以实际 flash 为准）；
- 字体不包含的汉字会显示方框，必须按下面的流程补字，不能依赖 Montserrat 或系统字体回退。

### 3.3 新增中文文案的流程（强制）

1. 先在 `design/design.md` 或对应设计稿里确定最终文案；
2. 把文案中**所有新出现的汉字和中文标点**追加到 `firmware/boards/shared/ui_status/fonts/ui_charset.txt`（注释行以 `#` 开头，空白会被忽略，重复字符会自动去重）；
3. 在仓库根目录运行：

   ```powershell
   pwsh -File firmware/boards/shared/ui_status/fonts/build_fonts.ps1
   ```

   脚本需要 Node.js 与 `npx`，会自动下载 `lv_font_conv`；生成四个 CJK 字体文件；
4. 检查生成文件体积和编译结果，确认目标字符串没有方框；
5. 如果新增的是状态字，还要检查 24 px 下 4 个汉字是否超出 `screen_width - 16`；超出时改文案，不要擅自缩字号。

当前 `ui_charset.txt` 已覆盖七状态主文案、确认面板、开机中文文案和常用标点。**已知缺口**：错误副文案「连接异常」中的「异」「常」尚未在清单中，若固件要显示该副文案，必须先把这两个字补进 `ui_charset.txt` 并重生成字体。

## 4. 布局

### 4.1 135 × 240（StickS3，主布局）

- 画布：135×240，安全边距 8 px；文字可用宽度 119 px。
- 顶栏：高 22 px；左侧 4 px BLE 点（x=8, y=9），设备名 12 px（x=16, y=4）；右侧电池壳 16×8（x=83, y=7），内部填充 12×5，正极 2×4；电量百分比右对齐（x≈101, 宽 30）；底部 1 px `green-line`。
- 轨道：外环 Ø104，圆心 `(67.5, 112)`，即 x=15.5、y=60；外环 2 px 实线（绿色 30%）；中环 Ø70，28 个 3×3 px 点，点半径 `70/2 - 2 = 33`；内环 Ø36，2 px 实线（绿色 20%）；两条 1 px 十字准线穿过外环（绿色 7%）。
- 核心：Ø7 px，绿色，10 px 柔光；待命/配对/聆听/转写为绿色，无信号为 `error`。
- 状态字：24 px 宋体，顶部对齐 y=166；最多 4 个汉字。
- 副文案 / 计时：10 px 细黑（计时为 Barlow 12 px 绿色），顶部对齐 y=195。
- 底部提示：10 px 细黑，底部对齐 y=234（距底 6 px），单行，超出省略。
- 确认态：隐藏轨道；面板 108×78，x=13.5、y=40；面板 header 顶部约 6 px、正文从约 24 px 开始；5 段进度条 14×2，x=8+i×19，y=69；状态字 y=130；底部操作提示两行，底部对齐 y=232（距底 8 px）。

```text
135 × 240
┌──────────────────────┐ 0
│ ● VS-FC30   ▮▮▮ 76% │ 顶栏 22
├──────────────────────┤ 22
│                      │
│        ╭──────╮      │  外环 Ø104，中心 (67.5, 112)
│       │  ····  │     │  中环 Ø70 / 28 点
│       │   ●    │     │  内环 Ø36 / 核心 7
│        ╰──────╯      │
│                      │
│         待命          │ 状态 24 px，y=166
│    按住主键 · 说话     │ 提示 10 px，底部 6 px
└──────────────────────┘ 240
```

### 4.2 128 × 128（Magiclick 2P5，紧凑布局）

- 画布：128×128，安全边距 4 px；文字可用宽度 112 px。
- 顶栏：高 16 px；BLE 点 4 px；设备名 12 px；电池壳 14×7，内部填充 10×4；电量百分比右对齐；底部 1 px `green-line`。
- 轨道：外环 Ø74，圆心 `(64, 54)`，即 x=27、y=17；中环 Ø50，28 个 3×3 点，点半径 `50/2 - 2 = 23`；内环 Ø26（2 px）；核心 Ø7；省略十字准线。
- 状态字：24 px 宋体，顶部对齐 y=85；因为可用宽度只有 112 px，文案必须 ≤4 个汉字。
- 副文案：紧凑布局不单独显示副文案；设备名等并入顶栏或底部提示。
- 底部提示：10 px 细黑，底部对齐 y=126（距底 2 px）。
- 聆听态计时并入提示行：`00:04 / 松开`；不再单独显示计时标签。
- 确认态：面板 108×50，x=10、y=8；header 顶部约 5 px、正文从约 18 px 开始（预览为避免 PIL 行高差异取 15 px）；5 段进度条 14×2，y=43；状态字 y=66；底部操作提示两行，底部对齐 y=124（距底 4 px）。
- 紧凑确认态是模态面板：面板 y=8 会压住 16 px 顶栏，**建议在确认态隐藏顶栏**（预览已按此绘制）；若必须保留顶栏，需要把面板下移到 y≥18，但那会与 y=66 的状态字冲突，不推荐。

```text
128 × 128
┌────────────────┐ 0
│ ● VS-FC30 76%  │ 顶栏 16
├────────────────┤ 16
│     ╭────╮     │  外环 Ø74，中心 (64, 54)
│    │ ···· │    │  中环 Ø50 / 28 点
│    │  ●   │    │  内环 Ø26 / 核心 7
│     ╰────╯     │
│      待命       │ 状态 24 px，y=85
│  按住主键·说话   │ 提示 10 px，底部 2 px
└────────────────┘ 128
```

### 4.3 布局 token 总表

| Token | 135×240 | 128×128 | 备注 |
| --- | --- | --- | --- |
| `screen_w/h` | 135×240 | 128×128 | 从 `board_lcd_config()` 读取 |
| `top_h` | 22 | 16 | 顶栏高度 |
| `orbit_d` | 104 | 74 | 外环直径 |
| `orbit_cx/cy` | 67.5 / 112 | 64 / 54 | 圆心，大屏用浮点，固件取整 67 |
| `mid_d` | 70 | 50 | 中环点阵直径 |
| `mid_dots` | 28 | 28 | 3×3 px/点，半径 `mid_d/2-2` |
| `inner_d` | 36 | 26 | 内环直径 |
| `core_d` | 7 | 7 | 中心核心；柔光 10 px |
| `status_y` | 166 | 85 | 状态字顶部对齐 |
| `sub_y` | 195 | — | 大屏副文案/计时 |
| `hint_bottom` | -6 | -2 | 底部提示距屏幕底 |
| `confirm_status_y` | 130 | 66 | 确认态状态字 |
| `panel_w/h` | 108×78 | 108×50 | 确认面板 |
| `panel_y` | 40 | 8 | 面板顶部 |
| `panel_header_y` | 6（固件 5） | 5（预览 4） | 相对面板顶 |
| `panel_body_y` | 24（固件 22） | 18（预览 15） | 相对面板顶 |
| `panel_bars_y` | 69（`h-9`） | 43（`h-7`） | 5 条，x=8+i×19，14×2 |
| `boot_line_w` | 118 | 90 | 开机中央线 |
| `boot_vs_dy` | -66 | -46 | VS 相对屏幕中线 |
| `boot_name_dy` | +18 | +18 | 开机名称 |
| `boot_sub_dy` | +38 | +38 | 开机副标题 |

> 安全区：135×240 左右各 8 px；128×128 左右各 4 px。任何状态字、提示、面板都不得越过安全区；状态字长于 4 个汉字时优先改文案，不缩字号。

## 5. 七状态

| # | Scene | 主状态字 | 副文案 / 计时 | 底部提示 | 轨道与视觉 | 主要动效 |
| --- | --- | --- | --- | --- | --- | --- |
| 01 | `BOOT` 开机 | `VS`（56 px Barlow）+「声 音 / 信 号」 | 「让声音成为文字」10 px `dim` | — | 全屏 `bg-boot`，无轨道 | 2.8 s 开机时间轴，见第 7 节 |
| 02 | `IDLE` 待命 | 待命 | — | 按住主键 · 说话 | 完整轨道；核心绿色；中环点阵缓慢旋转 | 核心呼吸 2800 ms；点阵 18 s/圈；状态 180 ms 淡入 |
| 03 | `PAIRING` 配对 | 配对 | `VS-FC30 · 蓝牙`（大屏） | 在桌面端选择设备 | 完整轨道；外环标记旋转；三环从核心向外扩散 | 三环 18→104 px、2.6 s 循环、错峰 860 ms；外环标记 25 s |
| 04 | `RECORDING` 聆听 | 聆听 | `00:04`（大屏，Barlow 12 绿）；小屏并入提示行 `00:04 / 松开` | 松开 · 发送 | 完整轨道；17 根 2 px 波形条覆盖中心 | 波形 4→24 px（小屏 3→16），380–840 ms 起伏、0–700 ms 错峰 |
| 05 | `TRANSCRIBING` 转写 | 转写 | 边缘识别（大屏） | 转写中 | 完整轨道；核心绿色；外环标记旋转 | 外环标记 25 s；无波形 |
| 06 | `CONFIRM` 请确认 | 请确认 | 面板 header「草稿 / 确认」+ 动态正文（例：确认后粘贴到 / 当前输入框） | 主键 · 粘贴 / 侧键 · 取消（两行） | 隐藏轨道；108×78 面板（小屏 108×50）；5 段进度条 | 面板 220 ms 淡入；状态 180 ms 淡入 |
| 07 | `ERROR` 无信号 | 无信号（`error` 色） | 连接异常（大屏；需补字后使用） | 连接中断 · 请重试 | 完整轨道；核心和状态字变 `error` | 错误核心呼吸 1200 ms（目标值；固件当前沿用 2800 ms） |

补充：

- `ui_status_set_advertising` 也进入 `PAIRING`，可用「未连接」+「按住主键 · 配对」文案；`ui_status_set_pairing(name)` 用「配对」+「{设备名} · 蓝牙」。
- `ui_status_set_idle_dimmed(true)` 只在待命态覆盖 50% 黑色遮罩，保留轨道；不新增第八个状态。
- `ui_status_set_output(icon="none")` 隐藏轨道，只保留文字，用于系统级提示。
- OTA 进度/重启沿用 `TRANSCRIBING` 场景，状态字可临时显示「更新中」/「重启」，提示行显示进度或「固件已更新」；这些文案必须已在 charset 中。

## 6. 动效

所有动画都用 `lv_anim_t`，动画句柄保存在 `s_*` 变量中，场景切换时先 `lv_anim_delete` 再重设，避免残留。

| 对象 | 动画 | 时长 / 曲线 | 触发场景 |
| --- | --- | --- | --- |
| 中心核心 | 不透明度 140→255（55%→100%），柔光 9→14 px | 2800 ms，ease-in-out，往返无限 | 所有有轨道的状态 |
| 中环点阵 | 旋转 0→360°（LVGL 0→3600） | 18000 ms，线性，无限 | 所有有轨道的状态 |
| 外环标记 | 旋转 0→360°（LVGL 0→3600） | 25000 ms，线性，无限 | 仅配对/转写 |
| 配对波纹 | 3 个同心圆，直径 18→104 px（小屏 12→74），透明度 55%→0，三环相位差 1/3、启动延迟 860 ms | 每环 2600 ms 循环；ease-out | 仅配对 |
| 聆听波形 | 17 根 2 px 条，高度 4→24 px（小屏 3→16），峰值数组不等，透明度 150→250 | 单程 380–840 ms，回程 420–940 ms，延迟 0–700 ms；全部无限交替 | 仅聆听 |
| 状态淡入 | 状态字不透明度 0→100% | 180 ms，ease-out | 所有场景切换 |
| 确认面板淡入 | 面板整体不透明度 0→100% | 220 ms，ease-out | 进入确认态 |
| 错误呼吸 | 核心不透明度 55%→100% | 1200 ms，ease-in-out，往返（目标值；当前固件可先沿用 2800 ms 核心呼吸） | 无信号 |
| 待机变暗 | 50% 黑色遮罩淡入 | 200 ms，线性 | `ui_status_set_idle_dimmed` |

波形细节（预览与固件目标）：

- 17 根条宽 2 px，中心间距 3 px，整体宽约 50 px；条的两端圆角 1 px。
- 高度序列不是简单正弦；峰值为 `[24,15,21,12,18,9,16,11,20,13,23,10,17,14,22,8,19]`（大屏），小屏按 2/3 缩放并下限 3 px。
- 每根条使用不同周期和相位，视觉上像「声音在跳」，不能是一排同步闪烁。
- 从聆听切到转写时，`stop_wave_anims()` 立即停止并把所有条复位为 3 px，再隐藏波形容器。

## 7. 开机动画与音效（2.8 s / 0.9 s）

开机层覆盖全屏 `bg-boot`，结束后露出当前场景（通常是配对）。时间轴：

| 时间 | 元素 | 动作 |
| --- | --- | --- |
| 0–450 ms | 1 px 扫描线 | 从 y=0 扫到屏幕 45%，透明度 0→60% |
| 120–800 ms | 中央 2 px 绿线 | 宽度 0→118 px（小屏 90 px），ease-out |
| 220–1050 ms | `VS` | Barlow ExtraBold 56 px，缩放 92%→100%，透明度 0→100% |
| 650–1200 ms | 「声 音 / 信 号」 | Noto Serif SC 12 px，绿色，字距 1 px，淡入 |
| 850–1350 ms | 「让声音成为文字」 | Noto Sans SC 10 px，`dim`，淡入 |
| 1350–2500 ms | 保持 | 扫描线继续下行至 100%，末端淡出 |
| 2500–2800 ms | 整层 | 透明度 100%→0，露出底层场景 |

版式：`VS` 在屏幕中线上下 -66 px（小屏 -46 px），名称在中线 +18 px，副标题在中线 +38 px；全部水平居中。

音效：与动画同时开始，约 0.9 s。

- 0–300 ms：110 Hz 低音渐入，220 Hz 泛音轻叠；
- 550 ms：660 Hz 双短脉冲（约 2×40 ms），像仪器自检；
- 700–900 ms：110 Hz 尾音衰减；
- 所有增益软件限幅，避免小喇叭破音；无循环、无开机后提示音。

## 8. 状态机与实现约定

### 8.1 状态与 API 映射

| 公开 API | Scene | 说明 |
| --- | --- | --- |
| `ui_status_init()` | `BOOT` → 默认 `IDLE` | 冷启动播放 2.8 s 开机层 |
| `ui_status_set_idle()` | `IDLE` | 待命；使用 `s_idle_hint_text` |
| `ui_status_set_advertising()` | `PAIRING` | 未连接/等待配对 |
| `ui_status_set_pairing(name)` | `PAIRING` | 显示设备名 + 蓝牙 |
| `ui_status_set_recording(session_id)` | `RECORDING` | 聆听；启动计时与波形 |
| `ui_status_set_partial_text(text)` | `TRANSCRIBING` | 转写中；显示边缘识别 |
| `ui_status_set_output(rgb, period_ms, low_battery_hint, title, text, icon)` | `CONFIRM` / `NONE` / `RECORDING` / `TRANSCRIBING` / `ERROR` / `IDLE` | `title="Confirm"` 进入确认面板；`icon="none"` 隐藏轨道；`icon="mic"` 聆听；`icon="thinking"` 转写；`icon="error"` 无信号；其余回待命 |
| `ui_status_set_error(message)` | `ERROR` | 状态「无信号」，副文案为 message，提示「连接中断 · 请重试」 |
| `ui_status_set_idle_dimmed(true)` | `IDLE` + 遮罩 | 待机变暗，不新增场景 |
| `ui_status_set_ota_progress(written, size)` | `TRANSCRIBING` | 状态「更新中」，副文案为百分比 |
| `ui_status_set_ota_rebooting()` | `TRANSCRIBING` | 状态「重启中」，副文案「固件已更新」 |
| `ui_status_set_battery` | 任意 | 顶栏电量；不改变 scene |

保留 `ui_status.h` 全部公开 API 与行为；新增状态只能扩展 `ui_scene_t`，不能绕过 `set_scene()` 直接改 label。

### 8.2 新增状态 / 新文案的固定流程

1. 在 `ui_scene_t` 增加 `UI_SCENE_*`；
2. 在 `set_scene()` 里设置状态字和提示；
3. 在 `apply_mode_locked()` 里决定轨道、波形、外环标记、面板的显示/隐藏，并启动/停止对应动画；
4. 在 `update_texts_locked()` 里设置文案、字号、对齐；
5. 把新文案的汉字补进 `ui_charset.txt`，重跑 `build_fonts.ps1`；
6. 在 `render_chinese_ui.py` 增加该状态的预览并重新生成 135×240 与 128×128 两套图；
7. 更新本文第 5 节状态表和第 6 节动效表。

### 8.3 布局与动画 token

- 所有尺寸从 `board_lcd_config().width/height` 推导；`s_compact = height < 180`。
- `create_top_bar/create_orbit/create_texts/create_panel/create_boot_layer` 内的数字是唯一布局来源；预览脚本中的 `FULL/COMPACT` dict 必须与它们保持同步。
- 所有对象用 `make_obj/make_circle/make_label` 创建；不引入位图、PNG、ARGB 猫图或 `ui_status_icons.c`。
- 动画回调只改样式（opacity/rotation/height），不创建/删除对象；切换场景时用保存的 `lv_anim_t *` 删除旧动画。
- UI 更新统一在 `s_lvgl_lock` 内；动画回调本身在 LVGL task 中执行，不重复加锁。
- 无显示板（`voicestick_c3`）不参与此组件构建。

### 8.4 确认面板专项约定

确认面板是唯一允许覆盖轨道的元素，排版必须遵守：

- 面板：108×78（大屏，y=40）/ 108×50（小屏，y=8），圆角 2 px，1 px 绿色描边（90/255）；
- header「草稿 / 确认」单独一行，固定在面板顶部 5–6 px，字号 9 px，颜色 `muted`；
- 正文从 header 下方开始：大屏约 24 px、小屏约 18 px；`LV_LABEL_LONG_WRAP`，高度 46 px（大屏）/24 px（小屏），**禁止用会把多行文本垂直居中的 helper**；
- 正文最多 2 行；超长省略，不滚动；
- 5 段进度条 14×2，x=8+i×19，底部 y=h-9（大屏）/h-7（小屏），不覆盖正文；
- 状态字「请确认」在面板下方 y=130（大屏）/66（小屏）；
- 操作提示两行「主键 · 粘贴」「侧键 · 取消」，底部对齐，大屏距底 8 px、小屏 4 px。

## 9. 预览与固件坐标对应

### 9.1 预览生成

在仓库根目录运行：

```powershell
python design\ui-preview\render_chinese_ui.py
```

脚本使用 `S = 4` 超采样，先按 4 倍尺寸绘制再缩放到展示尺寸。输出：

| 文件 | 尺寸 | 内容 |
| --- | --- | --- |
| `design/ui-preview/chinese/zh-a-sheet.png` | 2328×2350 | 135×240 七状态总览 + SPEC 色板 |
| `design/ui-preview/chinese/zh-a-sheet-<state>.png` | 540×960 / 张 | 135×240 单状态 |
| `design/ui-preview/chinese/zh-a-compact.png` | 1608×1134 | 128×128 七状态总览 |
| `design/ui-preview/chinese/zh-a-compact-<state>.png` | 512×512 / 张 | 128×128 单状态 |
| `design/ui-preview/chinese/zh-a-motion-sheet.png` | 1343×1768 | 配对 3 帧 + 聆听 3 帧 |
| `design/ui-preview/chinese/zh-a-motion-<state>-<n>.png` | 405×720 / 张 | 动效单帧 |

旧方向 B 的 `zh-b-sheet*.png` 与 `zh-compare.png` 保留作历史对照，脚本不再重写它们。

### 9.2 与固件的对应关系

**精确对应（按同一 token 实现）**

- 屏幕尺寸、顶栏高度、轨道直径/圆心、内环/中环/核心直径；
- 状态字 y=166（大屏）/85（小屏）；副文案 y=195；
- 确认面板 108×78 y=40 / 108×50 y=8；进度条 14×2，x=8+i×19，y=h-9 / h-7；
- 确认状态字 y=130 / 66；
- 底部提示距底：大屏 6 px、小屏 2 px；确认态提示距底 8 px / 4 px；
- 开机线宽 118 px / 90 px，VS 偏移 -66 / -46，名称 +18、副标题 +38。

**示意值 / 需要实现时对齐**

| 项目 | 预览值 | 固件当前/目标 | 说明 |
| --- | --- | --- | --- |
| 轨道圆心 x | 67.5 | 67（整数） | 135 宽屏的 0.5 px 取整差，肉眼不可见 |
| 状态字字距 | 2–3 px | 0（LVGL 默认） | 预览用 `draw_tracked` 模拟；若要还原，在 `s_status_label` 加 `text_letter_space` 2 |
| 面板 header / 正文（大屏） | 6 / 24 px | 5 / 22 px | 预览更宽松，避免 PIL 行高；设计基准取 6/24 |
| 面板 header / 正文（小屏） | 4 / 15 px | 5 / 18 px | 预览为避免 9 px 字体行高与 50 px 面板冲突而下移；设计基准取 5/18 |
| 小屏确认态顶栏 | 隐藏 | 已隐藏 | 固件在 `apply_mode_locked()` 中对 128×128 确认态隐藏顶栏，面板不再压住电量 |
| 配对波纹直径 | 18→104 px（小屏 12→74） | `pair_ring_anim_cb` 的 min/max 24/96（小屏 18/66），已接入 `start_pair_rings` | 预览为设计目标值；固件若要完全对齐，把 min 改 18、max 改 104（小屏 12/74） |
| 聆听波形峰值 | 4→24 px，余弦包络 | 固件当前 4→峰值数组 `[24,15,21,12,18,9,16,11,20,13,23,10,17,14,22,8,19]` | 形状略不同；两者都满足「4→24、明显起伏」，实机以固件数组为准可接受 |
| 错误核心呼吸 | 1200 ms | 当前沿用 2800 ms 核心呼吸 | 目标值，待独立动画 |
| 核心柔光 | 10 px 静态 + 呼吸时 9→14 px | `shadow_width = 3 + value/24`（约 9–14） | 预览用径向渐变近似 |
| 字体光栅化 | FreeType + 超采样 | LVGL 4 bpp 子集 | 预览字形更平滑；实机以 LVGL 渲染为准 |
| 色板 | sRGB 预览 | RGB565 屏 | 预览与实机存在色偏，验收以实机为准 |

> 预览不是像素级模拟器：它验证的是版式、层级、文案长度和动效节奏；实机验收还必须看真实字体、色偏、刷新和触摸/按键手感。

## 10. 验收清单

1. 运行 `python design\ui-preview\render_chinese_ui.py` 退出码 0，生成 `zh-a-sheet.png`（2328×2350）、`zh-a-compact.png`（1608×1134）、`zh-a-motion-sheet.png`（1343×1768）及全部单屏图。
2. 135×240 与 128×128 的确认面板 header 与正文不重叠；正文从 header 下方开始，进度条不压正文。
3. 聆听态 17 根波形条在 4→24 px（小屏 3→16）之间明显起伏，错峰可辨；切到转写后立即停止并复位。
4. 配对态可见 3 个不同半径/透明度的向外扩散圆环，最大到外环附近，不被裁切。
5. 七状态中文文案全部能在 `ui_charset.txt` 中找到；`build_fonts.ps1` 重生成后无方框、无缺字。
6. 135×240 与 128×128 的状态字、提示、面板均不越过安全区；状态字不截断。
7. 开机动画 2.8 s 完整播放，开机音约 0.9 s 且与动画同步（误差 <150 ms）；开机层结束后正确露出当前场景。
8. 状态切换 180 ms 淡入、确认面板 220 ms 淡入；切换后无残留动画、无闪烁。
9. LVGL 任务不阻塞 BLE；点阵旋转/核心呼吸/波形错峰在实机上肉眼可辨，帧率无明显掉帧。
10. 编译无警告；`ui_status` 不依赖猫图/PNG 资产；自定义字体增量在可接受范围。
11. 旧方向 B 资产（`zh-b-sheet*.png`、`zh-compare.png`）与 `design/ui-preview` 下其他历史图未被删除或覆盖。

## 11. 文件与版本

- 本文：`design/design.md`
- 预览脚本：`design/ui-preview/render_chinese_ui.py`
- 预览输出：`design/ui-preview/chinese/`
- 字体源：`design/ui-preview/fonts/NotoSerifSC-Regular.ttf`、`design/ui-preview/fonts/NotoSerifSC-SemiBold.ttf`
- 固件字体：`firmware/boards/shared/ui_status/fonts/`（`ui_charset.txt`、`build_fonts.ps1`、生成的 `ui_font_*.c`）
- 固件实现：`firmware/boards/shared/ui_status/ui_status.c`、`ui_fonts.h`
- 历史方向 B：`firmware/boards/shared/ui_status/DESIGN_SIGNAL.md` 与 `design/ui-preview/chinese/zh-b-*.png`（仅存档，不再作为实现基准）

变更记录：

- 2026-12：从方向 B「信号仪表」切换为方向 A「宋体典雅 / Signal Instrument 中文版」；重写本文件；预览脚本重写并新增确认面板修复、聆听波形强化、配对三环、动效关键帧；旧 B 预览保留。
