# BLE 配对说明

说明 VoiceStick 与桌面客户端的配对方式、Windows 在 0.4.5 之后的重配对问题、排查过程与遗留事项。

## 当前配对流程
- 设备只在**配对窗口**广播配对 UUID；系统“添加设备”和客户端配对框只能看到处于配对窗口的设备。
- 开机后已配对设备以 100ms 间隔向保存的主机广播最多 25 秒（快速重连窗口）。断开状态下按主键打开 60 秒配对窗口（同样 100ms）。普通断线也会重开 25 秒快速重连；之后每 500ms 广播。未配对设备窗口结束后停止广播。
- Windows 客户端先删除该设备在 Windows 的绑定，再连接；链路建立约 **300ms** 后用 `DeviceInformationCustomPairing` 做 Just Works 配对；失败则回退系统配对提示。配对成功后才读取加密的 `authorized` 特征。
- 当前固件把安全发起交给主机；0.4.5 旧固件会立即向新主机发 Security Request。

## Windows 重配对失败
### 现象
点“配对”约 1 秒后系统提示连接失败；稍后 Windows 又弹出“添加设备”，从那里配对可成功；时好时坏；对没有本机密钥的设备从不失败。

### 原因
ESP-IDF 6.1 的 `CONFIG_BT_NIMBLE_DEFER_CONN_EVENTS_UNTIL_CONNECT` 使 `BLE_GAP_EVENT_CONNECT` 延迟约 100ms（要读对端版本/特性）。若在窗口内收到仍有密钥的对端的配对请求，`ble_sm_chk_repeat_pairing` 返回 `BLE_HS_EBUSY`，设备回 Pairing Failed (0x08) 而不是上报 REPEAT_PAIRING。旧客户端在链路未建立时就 PairAsync（连接后约 60ms 发请求），于是断开报失败。

### 修复
客户端改为链路建立 300ms 后配对；固件不再主动发 Security Request。0.4.5 设备首次配对会走系统提示，重配对可无提示工作。

## 调试技巧
- 串口日志：release 版启用了 light sleep，StickS3 USB 串口会随睡眠消失；需要单独测试构建并把 `CONFIG_FREERTOS_USE_TICKLESS_IDLE=n`。禁止为此改 release 配置。
- NimBLE 调试：`CONFIG_BT_NIMBLE_LOG_LEVEL_DEBUG=y`、把最大日志级别设为 DEBUG、并在 `voice_ble_init` 早期 `esp_log_level_set("NimBLE", ESP_LOG_DEBUG)`。SMP L2CAP 通道 0x0006；SMP opcode：01 Pairing Request、05 Pairing Failed、0b Security Request。GAP 事件：0 connect、1 disconnect、10 encryption change、17 repeat pairing、27 pairing complete、38 link established；断开 reason 531=0x213 表示对端终止。
- Windows 日志：`%LOCALAPPDATA%\VoiceStick\VoiceStickApp.log`，关注 `starting Windows pairing`、`Windows custom pair: result=`、`Windows system pair: result=`、`authorized read`。

## 经验
- 先看双方带时间戳日志；两个错误猜测（Security Request 太早、删绑定后 Windows 需要时间）都被日志否定。
- 时好时坏时要找“第二条成功路径”（这里是系统“添加设备”通知）。
- 测试既要测首次配对，也要测同一主机重配对。
- 修复后删除临时 workaround。

## 遗留
- **重连广播隐私**：广播已不可发现，但仍带 `VS-XXXX` 名称和固定公共地址，附近扫描器仍可追踪。彻底方案是 LE privacy（RPA），需要各平台协议升级与最低客户端版本。
- **双向忘记设备**：客户端删除只清本机；设备仍保留密钥。需要“忘记此主机”控制命令（Windows 可 `UnpairAsync`）；macOS 需用户在系统设置删除。
