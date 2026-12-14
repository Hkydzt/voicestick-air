# VoiceStick UI 布局编辑指南（135×240）

所有坐标单位是逻辑像素，原点在屏幕左上角。设备是 135 宽 × 240 高，顶栏 20px、底部页脚线 y=219。

## 1. 纵向分区（改位置先按这张表）

| 区域 | y 坐标 | 说明 |
|---|---:|---|
| 顶栏 | 0–20 | VS AIR / 电池 / WiFi |
| 眉题（READY / LISTENING…） | 28 | `s_eyebrow_label` |
| 一级标题 | 46 | `s_status_label`，24px serif |
| 副标题 | 80 | `s_sub_label`，10px sans；鼠标模式会居中 |
| 主图标中心 | 125 | `s_orbit` 中心；鼠标准星也在这里 |
| 页脚分隔线 | 219 | `s_footer_line` |
| 底部操作提示 | 224–235 | `s_hint_label`，居中 |

## 2. 每个页面怎么改

### 待机 / 聆听 / 配对 / 识别
- 眉题、标题、副标题：`create_texts()` 和 `update_texts_locked()`；
- 圆环/波形/配对弧：`create_orbit()` 里的 `orbit_d`（直径）和 `orbit_cy`（中心 y）；
- 聆听计时器：`update_texts_locked()` 的 `s_timer_label`，当前右上 y=78；
- 待机功耗小字：`s_power_label` 当前右下，底部上方 30px。

### 鼠标模式（重点）
- 准星中心：`create_mouse_layer()` 的 `cy`，当前 **5**（相对屏幕中心 120，即绝对 y=125）；
- 准星大小：`rw` / `rh`；
- 下方操作说明：同一函数里 `legend`，当前 y=162，三行：
  `单击 · 左键 / 侧键 · 右键 / 长按 · 拖拽`；
- 顶部说明文字：`update_texts_locked()` 的 `UI_SCENE_MOUSE` 分支，当前居中，y=80。

### 确认 / 润色页
- 背景卡片：`s_confirm_card`，x=7、y=38、宽=135-14、紧凑屏高=170；
- 卡片内小标题：`s_confirm_draft_label`，y=46；
- 正文视口：`s_confirm_viewport`，x=13、y=58、宽=109、高=142；
- 正文自动滚动逻辑：`update_texts_locked()` 的 `UI_SCENE_CONFIRM` 分支；
- 正文现在用 `ui_font_sans_10`（带 CJK fallback），不要再改回 `ui_font_serif_24`，否则 24px 会撑出卡片。

### 滚轮模式
- 轨道：`s_wheel_rail`，x=屏幕中线、y=106、高=88；
- 滑块：`s_wheel_thumb`，y=135、高=30；运行时由 `ui_status_set_wheel_tilt(-1..1)` 随实际前后倾斜移动（滑轨 106–194）。
- 顶部说明：`UI_SCENE_WHEEL` 分支。

### 顶栏
- `create_top_bar()`：top_h=20，电池 12×6，WiFi 是 9×7 的独立图标组；
- 修改时保持 WiFi 组整体 `(top_h - 6) / 2`，不要单独挪某一根柱。

## 3. 改完怎么构建/烧录

```powershell
cd D:\ESP_Project\voicestick_repo\firmware
$env:IDF_TOOLS_PATH='C:\Espressif'
$env:IDF_PYTHON_ENV_PATH='C:\Espressif\tools\python\v6.0\venv'
. 'C:\esp\6.0\v6.0\esp-idf\export.ps1'
python "$env:IDF_PATH\tools\idf.py" -B build-ui build
python "$env:IDF_PATH\tools\idf.py" -B build-ui -p COM24 flash
```

## 4. 页面下方空白利用
鼠标页 y≈146–210 现在是操作说明区；如果后续要加设置/电量/连接状态，建议继续使用 **y=150–205** 这段安全区，底部 y=219 的页脚线以上至少留 10px。
