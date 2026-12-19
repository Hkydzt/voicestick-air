# AGENTS.md — VoiceStick 项目约定与上手指南

本文件面向参与本仓库开发的人与 AI 助手，记录**目录结构、构建/烧录、架构与编码约定、以及踩过的坑**。硬件设计约定见 `hardware/AGENTS.md`（按目录就近生效）。规范细则见 `docs/engineering-standards.md`；BLE 协议以 `docs/protocol.md` 为准。

## 项目构成

- `firmware/` — ESP-IDF 工程；板级在 `boards/`：M5Stack StickS3（`m5stack_stick_s3`）、Magiclick 2P5（`magiclick_2p5`）、自研 C3（`voicestick_c3`）；`sf32/` 用 SiFli SDK 单独构建。
- `desktop/` — `macos`（Swift 菜单栏 App）、`windows`（C++/Win32）、`linux`（GTK4）、`shared`（跨端共享头与单测）。
- `hardware/` — KiCad 工程与打样文件（见 `hardware/AGENTS.md`）。
- `docs/` — `protocol.md`（BLE 协议权威）、`release.md`、`ble-*.md`、`volcengine-asr.md`、`superpowers/specs/`（设计规格）。
- `design/` — UI 预览渲染与设计文档；`website/` — 官网；`scripts/`、`tools/` — 构建/烧录/图像工具。

## 构建与烧录（固件）

本机工具链：ESP-IDF v6.0 在 `C:\esp\6.0\v6.0\esp-idf`，工具在 `C:\Espressif`。

```powershell
$env:IDF_TOOLS_PATH='C:\Espressif'
$env:IDF_PYTHON_ENV_PATH='C:\Espressif\tools\python\v6.0\venv'
. 'C:\esp\6.0\v6.0\esp-idf\export.ps1'
cd firmware
python "$env:IDF_PATH\tools\idf.py" -B build-ui build        # StickS3
# 其它板：-B build-voicestick-c3 / -B build-magiclick-2p5
```

烧录：USB（USB Serial/JTAG，VID_303A，形如 COMxx）用 esptool 或 `idf.py -p COMx flash`；也可用 Windows 客户端「设备名 → 从本地固件文件更新…」（BLE 本地 OTA，免线）。**新买的 M5Stack StickS3（原厂固件）首次烧录**先看 `docs/flashing-new-sticks3_ZH.md`：原厂分区表不同，必须先 USB 整片擦除再按 4 个地址烧 4 段，不能只烧 app。`firmware/version.txt` 与根 `VERSION` 必须同步（OTA 判定依赖版本）。

## 构建与测试（桌面）

- Windows：`tools/build_windows.ps1 [-Configure] [-Test]`，产物 `desktop/windows/build-msvc/VoiceStick.exe`。**重链前必须先退出正在运行的 VoiceStick**（exe 被占用会链接失败）。
- macOS：`scripts/build-macos.sh` / `scripts/make-dmg.sh`；Linux：`desktop/linux`。
- 测试：`tools/build_windows.ps1 -Test` 运行 `desktop/windows/tests/core_tests.cc`（含 `desktop/shared/tests`）。改协议解析、快捷键手势、协调器状态机前先跑。

## 架构约定（简）

- 分层单向依赖：应用/协调器 → 传输（BLE/WiFi）→ `board_api` → 板实现；算法/协议解析层不依赖传输或存储，便于 PC 单测。
- 跨模块只经头文件公共 API；事件用回调注册；回调不做耗时操作，复杂处理投递到任务/UI 线程。
- 状态机优先：会话状态、OTA 阶段、配网流程用显式状态机，禁止散落布尔拼状态。
- 并发（FreeRTOS）：ISR 只置标志/入队；BLE/控制回调统一投递到 UI/app 任务处理；跨任务共享变量加锁或 stdatomic。

## 编码规范（简）

- 固件 C（`-Wall -Wextra -Werror`，零告警）；桌面 C++。UTF-8 + LF，4 空格缩进（`CMakeLists.txt` 用 tab，YAML 2 空格，见 `.editorconfig`）。
- 优先静态/有界缓冲；禁 `sprintf/strcpy/strcat`，用 `snprintf`；所有可能失败的调用检查返回值。
- 命名按模块前缀（`stick_s3_board_*`、`wifi_manager_*`、`voice_stick_coordinator`…）；内部函数 `static`；头文件只暴露公共 API。
- 细节见 `docs/engineering-standards.md`。

## 踩过的坑（务必知道）

- **音频采集任务栈**：加 WiFi 后内部最大连续块 <32KB，Opus 编码任务 32KB 栈必须放 PSRAM（`xTaskCreatePinnedToCoreWithCaps(..., MALLOC_CAP_SPIRAM)`，退出用 `vTaskDeleteWithCaps`）；否则 `ESP_ERR_NO_MEM` / 栈溢出重启。
- **WiFi 省电限速**：默认 `WIFI_PS_MIN_MODEM` 把 OTA 下行压到 ~40KB/s；`wifi_manager_init` 里 `esp_wifi_set_ps(WIFI_PS_NONE)`。
- **WiFi OTA 校验**：设备端不再做手动 PSA 流式 SHA（旧实现会误报 `sha_mismatch`），改由 `esp_ota_end` 校验整包镜像；`wifi_ota` 只保留大小/分区检查。
- **按键按下类型判定在固件**：用 `espressif__button` 手势事件，经 BLE `button.gesture` 原样上报（不直接做普通模式动作）；客户端 `ButtonRouter`（`desktop/shared/button_routing.h`）按 context 解析 `[button_gestures]` 表，`record_toggle` 经 `audio.capture_toggle` RPC 执行。
- **电池**：M5PM1 只有电压+充电状态，无电流计；电量用静息 OCV + 充满锚定 + 非对称平滑，忙（录音/WiFi/OTA）时保持，硬件上限约 ±2~5%。
- **开机音**：I2S DMA 缓冲要开大（如 8×1024 帧），否则启动时被 BLE/LVGL 抢占会断续（一卡一卡）。
- **烧录通道**：WiFi OTA 要求设备已是修复后固件；旧固件请用「从本地固件文件更新…」（BLE）或 USB。

## 提交

- Conventional Commits（`feat/fix/refactor/docs/test/chore/perf`），一次提交一件事，描述用中文。