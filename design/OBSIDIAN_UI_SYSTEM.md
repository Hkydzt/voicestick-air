# VoiceStick Air — Obsidian UI 设计语言

版本：0.2（绿色主色版，匹配开机 logo）  
目标屏幕：**135 × 240，ST7789，RGB565，LVGL**  
色彩来源：开机 logo `DESIGN_SIGNAL.md`（green #D3FF70 / bg #050706 / panel #101510）  
视觉稿：[obsidian-ui-sheet.png](ui-mockups/obsidian-ui-sheet.png)  
单屏：`design/ui-mockups/screens/`

## 1. 设计原则
1. **Near-black first**：背景几乎纯黑，界面只靠文字、细线、单一强调色建立层次；不用大色块和渐变。
2. **One accent**：整机只用一个强调色 **开机 logo 绿 #D3FF70**，用于“可操作/正在发生”的元素。
3. **Flat & thin**：纯色面 + 1px 细线 + 4–8px 圆角；不使用阴影、发光、玻璃、图片。
4. **Content first**：状态文字是主角；装饰只保留一个“核心环/波形/滚轮轨”这类功能性图形。
5. **Low refresh**：静态状态不持续重绘；动画只在必须表达“正在工作”时使用低帧率（≤10fps）。
6. **Legible at 135px**：正文 9.5–12px，标题 14–20px；中文用现有 CJK 字体，英文用 Barlow/Sans。

> 省电说明：ST7789 是透射式 LCD，黑色像素不会关闭背光。省电主要靠**降低背光亮度、减少动画/刷新、按空闲变暗/熄屏**；暗色主要提升观感与对比度。

## 2. 设计 Token

### 颜色
| Token | 值 | 用途 |
| --- | --- | --- |
| canvas | #050706 | 全屏背景（开机背景同源） |
| surface-1 | #101510 | 卡片/确认框 |
| surface-2 | #141B13 | 次级面板、按钮底 |
| surface-3 | #1A2318 | 选中/按下态 |
| hairline | #26331F | 1px 分隔线、卡片边 |
| hairline-strong | #36452C | 需要强调的边 |
| ink | #EFF5E6 | 主文字 |
| ink-muted | #C9D3BB | 次文字 |
| ink-subtle | #7F8A75 | 说明/页脚 |
| ink-tertiary | #6D7865 | 极弱信息（power 小字） |
| accent | #D3FF70 | 唯一强调色：录音、主按钮、光标点、对勾 |
| accent-hover | #E2FF9A | 按下/高亮 |
| success | #D3FF70 | 在线点、电量正常 |
| error | #FF6A4D | 错误、低电量危险 |
| charge | #FFC742 | 充电中 |

### 圆角
4px（小标签、波形条）/ 6px（卡片、确认框）/ 8px（大面板）/ 999px（仅圆形指示）。

### 间距
4 / 8 / 12 / 16 / 24px；屏幕左右安全边距 **8px**；顶部状态栏 16px；底部 hint 区 14px。

### 字体（逻辑像素）
| 级别 | 大小 | 字重 | 用途 |
| --- | --- | --- | --- |
| H1 | 20 | 600 | 待命等中心大标题 |
| H2 | 16 | 600 | 正在识别/错误 |
| H3 | 14 | 600 | 鼠标/滚轮模式标题 |
| Body | 11–12 | 400 | 识别文字、确认草稿 |
| Caption | 9–10 | 400 | 计时、说明 |
| Footer | 8–8.5 | 400 | 底部操作提示 |
| Power | 8 | 400 | 空闲屏 `~37mA` |

## 3. 组件规范

### 状态栏（所有界面）
- 高 16px；左侧 4px 在线点（success），设备名 9px（ink）。
- 右侧：电池外壳 16×8，1px hairline-strong，内部填充 success；右侧 1px 电极；百分比 8px（subtle）。
- 底部 1px hairline 分隔。
- 充电时百分比用 charge 色，并在电池左侧显示“充”（9px）。

### 中心状态图形
- **Idle core**：外环 Ø66（hairline-strong，1.2px）+ 内环 Ø48（hairline，0.8px）+ 中心 6px accent 圆点。
- **Listening waveform**：11 根 3px 圆角竖条，中心最高 38px；激活条用 accent，其余 hairline-strong；静态帧即可，播放时最多 10fps。
- **Thinking**：三点（accent 中间点 + hairline 两侧），不做无限旋转。
- **Mouse**：Ø60 外环 + 十字准线 + 中心 accent 4px 点。
- **Wheel**：垂直轨道 104px + 每 10px 细刻度 + 28px accent 滑块 + 上下 chevron。

### 按钮
- 主按钮：accent 填充，**深色文字**（#050706）10px，圆角 4，高 24，宽≥52。
- 次按钮：surface-2 填充 + hairline-strong 1px，muted 字。
- 触摸目标至少 **24px 高**。

### 确认卡片
- 8px 外距；surface-1 + 1px hairline + 6px 圆角；
- 顶部 1px accent 进度线；
- 文字 9.5–10px，行高 14–15px，左对齐；超过卡片高度时进入**自动上下循环滚动**；
- 底部两个按钮：取消（次）与发送（主）。

### 页脚提示
- 8–8.5px，ink-subtle，居中；固定一行，避免小屏换行；
- 录音中：`单击主键 · 停止录音`；确认：`主键粘贴 · 侧键取消`。

## 4. 屏幕清单（见视觉稿）
| # | 界面 | 关键元素 |
| --- | --- | --- |
| 01 | 待机 | 核心环、待命、底部提示、左上角 `~37mA` |
| 02 | 聆听 | 标题、计时、波形、partial 文案 |
| 03 | 识别/润色 | 三点、请稍候、润色说明 |
| 04 | 确认 | 卡片草稿、取消/发送、进度线 |
| 05 | 鼠标模式 | 准星、单击/侧键提示 |
| 06 | 滚轮模式 | 纵向轨道、滑块、上下箭头、校准/倾斜文案 |
| 07 | 错误 | 红色警告三角、错误文案、重试提示 |
| 08 | 低电量 | 电池图形、百分比、充电建议 |

## 5. 动效与省电
- **禁止**：持续旋转 spinner、全屏渐变、阴影、逐帧动画、图片轮播。
- **允许**：波形按 10fps 更新；确认文字滚动采用 **停下 → 下滚 → 回滚** 的缓慢循环；过渡用 120–180ms 淡入。
- 静止 15s → 背光 60–80/255（暗）；35s → 背光 0；连接空闲 5min / 断开 60s → 深睡。
- 暗色 + 低刷新可减少 CPU/LVGL 占用；LCD 省电仍以背光为主。

## 6. LVGL 落地映射
- 颜色：`lv_color_hex(0x010102)` 等；建议建立 `ui_theme` token 常量。
- 字体：`ui_font_sans_10_cjk / ui_font_sans_12_cjk / ui_font_serif_12 / ui_font_barlow_*`；正文优先 sans CJK。
- 组件：`make_obj` 纯色 + `lv_obj_set_style_border_width(1)`；避免 shadow。
- 滚动：确认文字使用固定视口 + 内容 label，垂直 `lv_anim` 往返（已实现）。
- 状态：沿用 `UI_SCENE_IDLE / RECORDING / TRANSCRIBING / CONFIRM / MOUSE / ERROR`，仅替换视觉。

## 7. 待确认
1. ✅ 强调色已确定：开机 logo 绿 **#D3FF70**（背景 #050706、面板 #101510）。
2. 待机屏中心是否保留“核心环”（当前视觉稿），还是只保留文字更极简？
3. 是否把 `~37mA` 显示在待机屏左上角，还是移到顶部状态栏/底栏？
4. 字体是否接受 Barlow/现有 CJK 字体，还是需要再引入 Geist/Inter（会增加固件体积）。
