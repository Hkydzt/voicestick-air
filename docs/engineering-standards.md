# 工程规范（VoiceStick 落地版）

> 参考同级团队的嵌入式工程规范，裁剪到本项目**可执行、可检查**的条目。原则：能机械检查的写成门禁，其余靠评审；规范让位于明确的功能/用户决定。
> 与 `hardware/AGENTS.md`（硬件设计）互补；BLE 协议以 `docs/protocol.md` 为准，冲突以文档为准。上手/构建见根 `AGENTS.md`。

## 1. 编码

- 语言：固件 C（ESP-IDF 默认），桌面 C++。文件 UTF-8 + LF，4 空格缩进（`CMakeLists.txt` 用 tab，YAML 2 空格，见 `.editorconfig`）。
- 编译：固件 `-Wall -Wextra -Werror`，**零告警**；新增告警按缺陷处理，不用 `#pragma` 压（确需豁免写原因）。
- 禁用：`sprintf/strcpy/strcat`（用 `snprintf` / 带终止的拷贝）、无界 VLA、隐式截断告警项。
- 长度：单 `.c/.cc` 建议 ≤ ~1000 行，函数 ≤ ~80 行，嵌套 ≤ 4 层；超出按职责拆分。
- 命名：按模块前缀；内部函数一律 `static`；头文件只暴露公共 API 与必要类型。
- 返回值：可能失败的调用必须检查；错误带上下文（协议层用 code + message，不接受只有码没有位置）。
- 内存：固件大缓冲优先静态/显式 PSRAM 分配，避免运行期碎片；实时任务（音频）栈/缓冲按需选内部 RAM 或 PSRAM。

## 2. 架构

- 分层单向依赖：应用/协调器 → 传输层（BLE/WiFi）→ `board_api` → 板实现；算法/协议解析层不依赖传输或存储（便于 PC 单测）。下层不得引用上层私有符号。
- 跨模块只经头文件公共 API，不共享可变全局；事件用回调注册，回调不做耗时操作，复杂处理派发到任务/UI 线程。
- 状态机优先：会话状态、OTA 阶段、配网流程用显式状态机，禁止散落布尔拼状态；新增流程先画状态图。
- 板级抽象：新增板卡实现 `board.h` 接口；通用逻辑放 `components/`，板差异放 `boards/<board>/`。

## 3. 并发与实时（FreeRTOS）

- ISR 只置标志/入队，不做业务、不阻塞、不喂狗。
- 跨任务/ISR 共享变量用锁或 `stdatomic`；BLE/控制回调统一投递到 UI/app 任务处理（本仓库已验证的单线程化模式，见 `voice_ble` 回调与 `app_event_task`）。
- 长耗时操作（flash 擦写、批量渲染、音频编码）拆分并保持喂狗节奏；实时音频任务注意栈大小与优先级/核绑定。
- WiFi/BLE 共存注意内存与空口时隙；高吞吐（OTA）显式设置 WiFi 省电策略与 I2S/USB 缓冲。

## 4. 可靠性

- 掉电安全写入：先写数据，最后写有效标记；只允许留下「无效记录」，不留「看似有效但损坏」。
- 完整性：解析顺序「长度 + magic → CRC → 字段」；固件 OTA 依赖 `esp_ota_end` 的整包镜像校验，另加镜像大小与分区容量检查。
- 断言：编译期 `_Static_assert` 校验协议常量/结构体尺寸/数组容量；运行期断言只在开发固件启用。
- 看门狗：主循环定期喂狗；新增长阻塞需评估并拆分。

## 5. 安全

- 敏感数据（ASR/LLM API key、凭据）放受保护 NVS/config，不进日志、不进广播/状态通知。
- BLE 配对/加密遵循现有 LESC/bond 流程；固件 OTA 只接受匹配型号且校验通过的镜像（`ReadLocalFirmwareImage` 的芯片/项目名校验）。
- 最小暴露：未声明命令返回 unsupported；所有长度/TLV 解析入口做边界检查。

## 6. 协议

- 多字节整数小端；不直接把 C 结构体映射线格式，按字节偏移读写；集中一套读写 helper，不在各模块重复定义。
- 长度字段计算前查溢出；未知字段按长度跳过；新增字段只追加，不改已有偏移/长度。
- 错误码沿用既有定义，不自造近义新码；能力变化用能力位/字段表达，不靠 App 版本推断。
- 文档优先：`docs/protocol.md` 与 `docs/superpowers/specs/` 高于代码；冲突以文档为准并修代码。

## 7. 测试与门禁

- 纯逻辑（协议解析、按键手势检测、协调器状态机、Ogg 封装）必须有 PC 单测，与源码同目录、可独立编译（`desktop/windows/tests/core_tests.cc`、`desktop/shared/tests/`）；每个非平凡函数至少一个失败路径用例。
- 提交前：`tools/build_windows.ps1 -Test` 通过；固件改动 `idf.py -B build-ui build` 通过；协议/时序/状态机改动先跑单测再上机。
- 上机验证：关键链路（配对→录音→ASR→粘贴、OTA、配网、摇晃删除、按键手势）改动后跑一次全流程；时序相关（DMA/帧率/队列）观察长时间运行。
- 体积/内存：固件关注 internal RAM（任务栈/缓冲）与 flash app 分区余量；桌面关注 core_tests 通过。

## 8. 文档与流程

- Conventional Commits（`feat/fix/refactor/docs/test/chore/perf`），一次提交一件事，描述用中文。
- 设计规格放 `docs/superpowers/specs/` 或 `design/`；重大取舍记 `ARCHITECTURE`/设计文档并用编号（D1、D2…）记录，含「为什么不做」。
- 新增命令/字段应在协议文档找到出处；找不到出处的视为臆造，不进固件。
- 新板/新功能同步更新 README 与相关 `AGENTS.md` / 规范。

## 附：可选进阶（来自参考项目，按需再引入）

- 机械门禁：`lint`（禁用函数/行数/头文件实现检查）、`size-check`（镜像体积基线）、`stack`（`-fstack-usage` 单帧上限）、`.githooks/pre-push`。
- 静态分析：`cppcheck --addon=misra` 接入构建。
- 协议模糊测试与覆盖率统计。
这些在本仓库尚未搭建，作为后续增强项，不做强制。
