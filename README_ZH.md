# VoiceStick Air 语音输入与空中鼠标

[English](README.md) · 简体中文

VoiceStick Air 是基于 **M5Stack StickS3（ESP32-S3）** 的 BLE 语音输入 + 空中鼠标设备：
录音后经 ASR 识别、可选本地 LLM 润色，再把结果粘贴到当前输入框；同时支持 BLE 空中鼠标、
倾斜手势、滚轮模式和短提示音。

> 本仓库是 [78/voicestick](https://github.com/78/voicestick) 的**维护分支（fork）**，
> **不打算合并回官方仓库**。官方仓库只作为“同步有用修复/功能”的来源，按需挑选同步。

## 当前状态

- 固件 / 客户端版本：**0.6.49**
- 主要目标硬件：**M5Stack StickS3**，135×240 ST7789，BMI270 IMU，ES8311 音频
- Windows 客户端是主要测试客户端；macOS / Linux 源码保留
- 空中鼠标只走 **BLE**（早期 WiFi/UDP 鼠标路径已移除）

## 功能概览

### 语音输入
- 主键单击：开始录音；再单击停止（默认点击说话 click-to-talk）。
- 固件从 ES8311 采集 16kHz 单声道 PCM，Opus 编码后经 BLE 发送。
- 客户端支持 VoiceStick Cloud 与 OpenAI Realtime ASR。
- **两段式润色**：先做意图分析，再按意图去重改写；没有配置 LLM Key 时使用本地规则去重。
- 悬浮窗显示 正在聆听 / 正在识别 / 润色中；最终草稿可编辑，主键单击或“发送”确认，
  侧键或“取消”放弃。
- 确认方式支持立即、倒计时、手动；默认 1 秒倒计时。
- **摇一摇删除**：录音中和确认草稿都可删除最后一句；删除的短语会被跟踪，后续 ASR
  的 partial/final 不会再把它补回来。
- 粘贴后默认按 Enter 发送（可在设置中关闭 auto_enter）。Claude Desktop 粘贴后使用
  **Ctrl+Enter** 发送，其他程序保持 Enter。

### 空中鼠标与倾斜
- **主键三击**切换鼠标模式。
- 鼠标数据使用二进制 0x11 帧，**200Hz、2M PHY、7.5ms 连接间隔、latency 0**；
  客户端用 One-Euro 滤波，兼顾顺滑与低延迟。
- 鼠标模式按键：
  - 主键单击 = 左键单击
  - 主键双击 = 左键双击
  - 主键长按 = 按住左键拖拽
  - 侧键单击 = 右键
  - 侧键双击 = 滚轮一格
  - 侧键长按 = 倾斜上下滚动滚轮
- **普通模式滚轮模式**：按住主键进入（屏幕提示“滚轮模式：校准中，请保持不动”，
  校准完成变为“滚轮模式：倾斜滚动”并“叮”一声）；前后倾斜滚动，松开退出。
  普通模式滚轮滚动**当前焦点输入框所在窗口**；鼠标模式滚轮**跟随鼠标光标**。
- 条件倾斜手势：普通模式按住侧键时，左右倾斜可触发上一个/下一个任务；倾斜采样
  只在按住侧键期间进行。

### 设备 UI
- LVGL 状态界面：空闲、聆听、转写、确认、错误、鼠标模式。
- 顶栏右上角显示电量百分比和充电标记。
- 实时估算电流以小字 `~NNmA` 显示，**只在空闲界面显示**，不会与识别/润色文字重叠。
- 确认界面的长文本使用可裁剪视口，**缓慢向下滚动到底再缓慢回滚**，循环显示，避免被截断。
- 屏幕策略：约 15s 变暗、约 35s 熄屏；连接空闲 **5 分钟**进深睡，未连接 **60 秒**进深睡；
  鼠标模式以最后一次真实光标移动（≥20 px/s）为活动，静止陀螺噪声不会阻止待机。

### 提示音
- 录音开始：上行两音 C6→E6；结束：下行 E6→C6。
- 进入/退出鼠标模式：上行/下行两音。
- 鼠标校准完成：单声“叮”；润色完成：E6→G6。
- 摇一摇删除：短“嗒”（只在录音停止后播放，避免抢 I2S）。
- 错误：低音下行两音。
- 音量可在设置中调整（0/20/40/60/80/100%，含静音），保存在客户端配置并通过
  `audio.volume` 下发给设备。

### 电量/功耗统计
- M5PM1 没有电流计，电流是**软件估算**（基础电流 + 屏幕/BLE/WiFi/录音/鼠标状态）。
- 固件每次启动累计估算 mAh，每 60 秒发送 `power.stats`，也支持 `power.get_stats`。
- Windows 托盘提示显示“功耗≈XmA / 本次 Y mAh”。深睡时 BLE 和统计定时器都停止，
  不会传输；唤醒后本次 mAh 从 0 重新累计。

## 按键映射（普通模式）

| 手势 | 默认功能 |
| --- | --- |
| 主键单击 | 开始/停止录音（点击说话） |
| 主键双击 | 取消当前识别 / 恢复上次输入（`primary_double=none` 时） |
| 主键长按 | 进入滚轮模式（倾斜滚动，松开退出） |
| 主键三击 | 切换鼠标模式 |
| 侧键单击 | 聚焦/切换到下一个可编辑输入框 |
| 侧键长按 | 切换任务（可配置）+ 按住期间倾斜手势 |

手势动作可在 **设置 → 按键手势…** 中修改，保存在 `config.toml` 的
`[button_gestures]` / `[tilt_gestures]`。

## 设置项（Windows 客户端）

ASR 服务商与 Key、默认输出方式、发送确认方式、auto_enter、热词（可从历史生成）、
润色模型/Base URL/Key/输出语言、悬浮窗字体与大小、主题强调色、鼠标 X/Y 灵敏度、
**音效音量**、按键/倾斜手势、调试音频缓存与设备日志。

## 仓库结构

- `firmware/` — ESP-IDF 工程；`firmware/boards/` 下为 StickS3 / Magiclick 2P5 / C3
- `desktop/windows/` — Windows C++/Win32 客户端（主要客户端）
- `desktop/macos/`、`desktop/linux/` — 其他平台客户端
- `desktop/shared/` — 手势/倾斜/音频共享代码与单测
- `hardware/` — KiCad 工程与外壳文件
- `docs/` — 协议、发布流程、BLE 笔记、规范与测试清单
- `tools/` — 构建/烧录/串口/BLE 辅助脚本

## 硬件目标（StickS3）

- MCU：ESP32-S3-PICO-1-N8R8，8MB Flash / 8MB PSRAM
- 主键 GPIO11（`primary`），侧键 GPIO12（`secondary`），PMIC IRQ GPIO13
- IMU：BMI270（加速度 + 陀螺仪，I2C）
- 音频：ES8311，16kHz/16bit/单声道，I2S
- 屏幕：135×240 ST7789，LVGL；背光 GPIO38
- 电源：M5PM1（只有电压与充电状态，无电流 ADC）

其他支持：Magiclick 2P5（128×128 LCD、ES8311）、VoiceStick C3 v1（ESP32-C3、
PDM 麦克风、WS2812 状态灯）。

## 构建

### 固件（ESP-IDF v6.x）
```powershell
$env:IDF_TOOLS_PATH='C:\Espressif'
$env:IDF_PYTHON_ENV_PATH='C:\Espressif\tools\python\v6.0\venv'
. 'C:\esp\6.0\v6.0\esp-idf\export.ps1'
cd firmware
python "$env:IDF_PATH\tools\idf.py" -B build-ui build
python "$env:IDF_PATH\tools\idf.py" -B build-ui -p COMx flash
```
其他板：`-B build-voicestick-c3` / `-B build-magiclick-2p5`。

> **新买的 M5Stack StickS3 第一次烧录**（还是原厂固件）请先看 [docs/flashing-new-sticks3_ZH.md](docs/flashing-new-sticks3_ZH.md)。**推荐直接烧仓库里的合并固件 `dist/VoiceStick-0.6.49-merged.bin` 到 `0x0`（一条命令）**；手工方式才需要先 USB 整片擦除，再按 4 个地址写 bootloader、partition table、ota_data_initial、app，不能只烧 app 到 `0x10000`。

### Windows 客户端
先退出正在运行的 VoiceStick，再：
```powershell
$env:CMAKE_BUILD_PARALLEL_LEVEL='1'
tools\build_windows.ps1 -Test
```
产物：`desktop/windows/build-msvc/VoiceStick.exe`。

## 文档
- [docs/README_ZH.md](docs/README_ZH.md) — 文档索引（中文/English）
- [docs/protocol_ZH.md](docs/protocol_ZH.md) — BLE 协议中文说明
- [docs/new_feature_test_plan.md](docs/new_feature_test_plan.md) — 新功能测试清单

## Fork 维护与同步官方

本仓库 remote：
- `origin` = `https://github.com/Hkydzt/voicestick`（我们的 fork，日常提交/推送）
- `upstream` = `https://github.com/78/voicestick`（官方，**只 fetch，不 push**）

不要把上游历史整体合并（两边历史不相关）。需要同步官方某个修复/功能时：

1. `git fetch upstream`
2. 查看具体提交：`git show <hash>`
3. cherry-pick 或手工移植：`git cherry-pick <hash>`（或只复制最小改动）
4. 编译测试后 `git push origin main`

只移植符合本 fork 硬件/功能的改动，不要用官方快照覆盖本 fork。