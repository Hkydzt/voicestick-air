# VoiceStick BLE 协议（v2）中文说明

本文件是 [protocol.md](protocol.md) 的中文参考，描述本 fork 当前固件（0.6.44）的实际协议。
所有多字节字段小端。

## GATT
服务：`8f2f0b84-6e6f-4b23-88f7-3a3ceafc5100`
| 特征 | UUID | 方向 | 属性 |
| --- | --- | --- | --- |
| audio_tx | 8f2f0b84-6e6f-4b23-88f7-3a3ceafc5101 | 设备→主机 | notify |
| state_tx / control_tx | 8f2f0b84-6e6f-4b23-88f7-3a3ceafc5102 | 设备→主机 | notify |
| control_rx | 8f2f0b84-6e6f-4b23-88f7-3a3ceafc5103 | 主机→设备 | write without response |

## 广告/配对/授权
- 设备名 `VS-XXXX`（MAC 后两字节）；配对窗口内才广播配对 UUID。
- 已配对设备开机快速重连窗口 25s（100ms）；断线重连同；之后 500ms 广播。
- 主机在配对窗口发起配对；设备仅在加密链路上允许读取 `authorized`。
- 当前固件连接空闲 5 分钟深睡、断开 60 秒深睡（可由 Kconfig 调整）。

## 二进制分帧
标准头：`version=2, type, uint16 len`（4字节），随后 payload。
| type | 含义 |
| --- | --- |
| 0x00 | Link wake-up / NOP |
| 0x01/0x02 | Audio START/DATA（Opus） |
| 0x03 | IMU 帧（accel [+gyro]） |
| 0x04 | Input 帧（按键快照） |
| 0x10 | Control 单 JSON 帧 |
| 0x1F | Control 分块 JSON |
| 0x11 | 二进制鼠标帧 |
| 0x20-0x23 | OTA begin/data/end/abort |

### 二进制鼠标帧 0x11
```
uint8 sub   // 1=move, 2=wheel
int16 a     // move:dx ; wheel:delta
int16 b     // move:dy ; wheel:0
```
鼠标模式由**主键三击**切换；200Hz、2M PHY、7.5ms/latency0。

## Control JSON-RPC
请求：`{"id":n,"method":"...","params":{...}}`
成功：`{"id":n,"result":{...}}`；失败：`{"id":n,"error":{"code":"...","message":"..."}}`

基础方法：`device.get_info`、`device.reset`、`stream.start`、`stream.renew`、`stream.stop`、`link.set_nop_window`、`display.set`、`output.set`、`mouse.net`、WiFi 配网/OTA 系列。

当前扩展方法：
| 方法 | 参数 | 结果/说明 |
| --- | --- | --- |
| audio.cue | {"kind":1..7} | 1 鼠标进入、2 退出、3 校准完成、4 摇一摇成功、5 无可删、6 错误、7 润色完成；采集/音频管线运行时忽略 |
| audio.volume | {"volume":0..100} | 设置提示音音量 |
| mouse.mode | {"on":bool} | 手动切换鼠标模式（测试用） |
| wheel.mode | {"on":bool} | 手动切换普通模式滚轮（测试用） |
| power.get_stats | {} | est_ma/session_mah/battery_percent/state |

stream.start 支持 input / audio_in / imu：
- audio_in：Opus、16k、单声道、60ms；trigger immediate/button_hold/button_toggle。
- imu：accel 必选，gyro 可选；rate 50/100/200；lease 500–5000ms，需 renew。

## 事件（state_tx）
常见：`device.heartbeat`（每5s，uptime_s）、`power.stats`（每60s）、`battery.changed`、`button.gesture`、`mouse.mode.on/off`、`mouse.double`、`mouse.next/prev`、`mouse.down/up`、`tilt.gesture`、`ota.progress/done/error`。

## 快捷手势（当前固件）
普通模式：主键单击=录音切换；双击=取消/恢复上次输入（primary_double=none）；长按=滚轮模式；三击=鼠标模式。侧键单击=聚焦下一个输入框；长按=切换任务（可配置）；按住时左右倾斜可触发任务切换。
鼠标模式：主键单击=左键；双击=左双击；长按=按住左键；侧键单击=右键；双击=滚轮一格；长按+倾斜=连续滚轮。

## OTA
参考 protocol.md 的 3MB 双 OTA 分区与 0x20/0x21/0x22/0x23 帧；整包校验由 `esp_ota_end` 完成。

## 兼容性
v2 主机需先握手；旧版协议设备保留仅用于固件升级。客服端必须忽略不认识的 0x11 鼠标帧，同时仍可使用 JSON mouse.* 事件。
