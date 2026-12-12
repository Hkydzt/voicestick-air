# Windows 下 BLE 空闲功耗（调查暂停）

状态：暂停。本文档没有超出固件现有实现的改动。

## 目标
连接但不录音时，尽量降低射频占空比，同时不依赖深睡。深睡保留给长时间不用（当前连接空闲 5 分钟、断开 60 秒）。

固件侧已做的省电：CPU 降频/进入 light sleep、LED 关闭、PDM 麦克风关闭、controller modem sleep。剩余问题是连接间隔与外设 latency，由中心设备（PC）决定。

## 当前行为
- 正常链路（含录音）：连接 3 秒后请求 45–60ms、latency 30、6 秒 supervision timeout。
- OTA：15–30ms、latency 0、4 秒超时；100Hz IMU 流：15ms、latency 0、4 秒。
- 使用 L2CAP Connection Parameter Update（`ble_l2cap_sig_update`），不用 LL 流程（部分 Windows 控制器会不回应，40 秒后断开 reason 0x22/546）。
- OTA 时 Windows 客户端保持 `ThroughputOptimized` 请求。
- 本 fork 已把“连接空闲深睡”默认设为 300 秒（`CONFIG_VOICE_STICK_CONNECTED_SLEEP_TIMEOUT_S=300`），与旧调查里的 0（永不深睡）不同。

## Windows 实测结论（旧 50–200ms 参数时代）
- Windows 总是接受 L2CAP 请求（约 60ms 内回应），但**不会应用比其 30ms 默认更慢的间隔**。
- 更快请求（15ms/30ms）会在几百毫秒内生效；15ms→30ms 也能恢复。
- App 一旦持有 `RequestPreferredConnectionParameters`，Windows 会拒绝设备所有请求（status 16）。
- 快速重连后 Windows 会沿用上次生效的参数 0.3–0.5s；设备重启约 1 分钟后不会。

## 待办
1. 用 HCI trace（btvs + Wireshark）确认 Windows 是否发 LE Connection Update。
2. 在 Intel/Realtek 笔记本网卡上复测。
3. 评估启用 PPCP 特征（会移动后续属性句柄，可能要求重新配对）。
4. 再决定客户端是否持有 PowerOptimized（当前仅固件请求，未长期持有）。

## 测试工具
重连脚本：循环重启 VoiceStick.exe、抓串口约 80 秒，匹配 `requested ... conn interval`、`conn params request accepted`、`conn updated`。
