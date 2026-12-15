# VoiceStick WiFi 最小闭环设计（BLE 配网 + WiFi OTA）

状态：实现中。用户已选择「WiFi 最小闭环（推荐）」：语音主链路继续走 BLE，WiFi 只用于配网和固件下载。

## 决策

- 传输路径：方案 A。电脑本地起临时 HTTP 服务托管固件文件，设备通过已配对的 WiFi 直接下载。设备不需要访问公网，也不需要发布 manifest。
- 配网方式：Windows 客户端通过 BLE 控制通道调用设备 RPC，设备扫描附近 WiFi 并把结果回传给 Windows；用户在 Windows 对话框选择 SSID、输入密码后下发。
- 凭据存储：设备 esp_wifi 使用 NVS 持久化（WIFI_STORAGE_FLASH），重启后自动重连上一次成功的网络。
- 安全校验：电脑侧计算固件 SHA-256，设备下载完成后校验 SHA-256 再切换启动分区；同时校验镜像大小和分区容量。
- 兼容性：WiFi 初始化在 BLE 开始广播之后异步执行，不能拖慢 BLE 启动；WiFi 下载期间和 BLE OTA 互斥。

## BLE RPC 协议

所有请求/响应都走现有控制通道 voice_ble_send_control_json，单条 JSON 必须 <= 1024 字节（VOICE_BLE_MAX_CONTROL_MESSAGE_BYTES）。扫描结果最多返回 12 个网络，按信号从强到弱，SSID 去重，空 SSID 不返回。

| method | params | 成功 result |
| --- | --- | --- |
| wifi.status | 无 | {"wifi_ready":true,"connected":false,"ssid":"","ip":"","rssi":0} |
| wifi.scan | 无 | {"networks":[{"ssid":"Office","rssi":-46,"secure":true,"channel":6}]} |
| wifi.connect | {"ssid":"Office","password":"..."} | {"connecting":true}，随后通过事件 wifi.changed 通知最终状态 |
| wifi.disconnect | 无 | {} |
| wifi.ota.start | {"url":"http://192.168.1.8:51234/fw.bin","sha256":"64位hex","size":1910704} | {"started":true} |

事件（voice_ble_send_event）：

- wifi.changed，data {"state":"connecting|connected|failed|disconnected","ssid":"Office","ip":"192.168.1.23","error_code":"auth_failed|network_not_found|timeout|failed"}
- ota.progress，data {"written":123456,"size":1910704}
- ota.done，data {"reboot_ms":1500}

错误码：busy（已有 WiFi 操作或 OTA）、wifi_unavailable（WiFi 初始化失败）、invalid_params、ota_failed。

## 设备端实现

新增 firmware/components/wifi_manager/：

- include/wifi_manager.h
  - esp_err_t wifi_manager_init(void);
  - bool wifi_manager_ready(void);
  - typedef struct { char ssid[33]; int8_t rssi; bool secure; uint8_t channel; } wifi_scan_entry_t;
  - esp_err_t wifi_manager_scan(wifi_scan_entry_t *out, size_t max, size_t *count);
  - esp_err_t wifi_manager_connect(const char *ssid, const char *password);
  - esp_err_t wifi_manager_disconnect(void);
  - typedef struct { bool connected; bool connecting; char ssid[33]; char ip[16]; int8_t rssi; } wifi_manager_status_t;
  - void wifi_manager_get_status(wifi_manager_status_t *out);
  - typedef void (*wifi_manager_event_cb_t)(const char *state, const char *ssid, const char *ip, const char *error_code);
  - void wifi_manager_set_event_callback(wifi_manager_event_cb_t cb);
- 实现要点：esp_netif_init()、esp_event_loop_create_default()（已存在则忽略 ESP_ERR_INVALID_STATE）、创建 STA netif、esp_wifi_init、esp_wifi_set_mode(WIFI_MODE_STA)、esp_wifi_start。注册 WIFI_EVENT_STA_START/GOT_IP/DISCONNECTED。所有阻塞操作（scan/connect）在内部任务执行，RPC 层不阻塞 app event 任务。
- 连接状态机：connecting -> 15 秒内收到 GOT_IP 则 connected；否则 failed 并带 error_code（WIFI_REASON_NO_AP_FOUND->network_not_found，WIFI_REASON_AUTH_FAIL/4WAY_HANDSHAKE_TIMEOUT->auth_failed，其余 timeout/failed）。启动时若 NVS 有配置，自动尝试重连但不上报 connecting 事件。
- 内存：scan 使用 esp_wifi_scan_get_ap_records 取最多 20 条记录后筛 12 条；结果用静态缓冲 + 互斥锁，避免大块堆分配。

新增 firmware/components/wifi_ota/：

- include/wifi_ota.h
  - esp_err_t wifi_ota_start(const char *url, const char *sha256_hex, uint32_t expected_size, void (*on_progress)(uint32_t written, uint32_t size), void (*on_done)(void), void (*on_error)(const char *code));
  - bool wifi_ota_is_active(void);
- 实现要点：独立任务；esp_http_client_config_t 用 url、timeout_ms=30000、buffer_size=4096；esp_http_client_open(client, 0) + esp_http_client_fetch_headers 得到 content_length；与 expected_size 不一致则报 size_mismatch；分区用 esp_ota_get_next_update_partition(NULL)，容量不足报 partition_too_small；esp_ota_begin(partition, size, &handle)，循环 esp_http_client_read -> esp_ota_write -> mbedtls_sha256_update，每 64 KiB 回调一次进度；读完后 mbedtls_sha256_finish 与 sha256_hex 比较，不一致 esp_ota_abort 并报 sha_mismatch；成功后 esp_ota_end、esp_ota_set_boot_partition、回调 on_done，vTaskDelay(pdMS_TO_TICKS(1500)) 后 esp_restart()。失败统一 esp_ota_abort。
- 启动前检查 voice_ble_ota_is_active() 和 wifi_ota_is_active()，已占用则返回 busy。

集成到 firmware/main/main.c：

- 在 app_main 的 voice_ble_start_advertising() 之后调用 wifi_manager_init() 并注册事件回调；初始化失败只 ESP_LOGW，不影响 BLE。
- wifi.changed 回调里用 voice_ble_send_event("wifi.changed", esp_timer_get_time()/1000, data_json) 上报；若连接成功，同时 note_activity()。
- 新增 RPC handler：handle_rpc_wifi_status、handle_rpc_wifi_scan、handle_rpc_wifi_connect、handle_rpc_wifi_disconnect、handle_rpc_wifi_ota_start，在 handle_control_rpc 的链式分支里接入。
- WiFi OTA 开始前检查 s_ota_updating || voice_ble_ota_is_active() || wifi_ota_is_active()，占用则 send_rpc_error(..., "busy", ...)。开始后调用 queue_app_event_with_ota(APP_EVENT_OTA_BEGIN, 0, size)（通过主线程更新 UI），进度回调排队 APP_EVENT_OTA_PROGRESS，完成回调排队 APP_EVENT_OTA_DONE。错误回调排队 APP_EVENT_OTA_END 并记录日志。
- 注意 queue_app_event_with_ota 是 static，WiFi 集成代码写在同一 main.c 内即可直接调用；若拆到独立文件，需要提供非 static 的 app_post_ota_event() 包装。

## Windows 客户端实现

新增 desktop/windows/src/http_server.h/.cc：

- class LocalHttpServer：bool Start(const std::wstring& file_path, std::string* url, std::string* error)，void Stop()。
- 绑定 AF_INET/SOCK_STREAM 到 INADDR_ANY 的临时端口；用 GetAdaptersAddresses(AF_INET, ...) 找第一个非回环、已启用 IPv4 地址；URL http://<ip>:<port>/<随机 token>.bin。
- 后台线程 accept，只接受路径匹配 token 的 GET，返回 Content-Type: application/octet-stream + Content-Length + 文件字节；其他路径 404；Stop() 关闭监听 socket 并 join。只读单个文件，支持 Range 不需要。

新增 desktop/windows/src/wifi_dialog.h/.cc：

- 模态对话框，标题「WiFi 配网」。
- 控件：状态文本、扫描按钮、网络列表（ListBox，显示 SSID + 信号 + 锁图标）、SSID 编辑框、密码编辑框、连接按钮、断开按钮、关闭按钮。
- 打开时自动扫描；Scan 调 BleCentral::WifiScan；选择列表项填充 SSID；连接调 BleCentral::WifiConnect，显示「正在连接…」，事件回调更新状态。
- 所有中文文案 UTF-8 源文件，使用现有 dpi_util 字体。

扩展 ble_protocol.h/.cc：

- ControlRpcResponse 增加 std::string result_json;（保存 result 的原始未格式化 JSON）。
- ControlEvent 增加 std::optional<uint32_t> written;、std::optional<uint32_t> size;、std::optional<uint32_t> reboot_ms;。
- ParseControlMessage 对 RPC 响应保存 result_json；对事件解析 wifi.changed 的 state/ssid/ip/error_code、ota.progress 的 written/size、ota.done 的 reboot_ms。
- 增加小型 JSON 提取 helper（cJSON 已在 third_party/cjson）。

扩展 BleCentral 接口（voice_stick_coordinator.h / ble_central_win.h/.cc）：

- void WifiScan(const std::string& device_id, std::function<void(bool, std::vector<WifiNetwork>, std::string)> cb);
- void WifiConnect(const std::string& device_id, const std::string& ssid, const std::string& password, std::function<void(bool, std::string)> cb);
- void WifiStatus(const std::string& device_id, std::function<void(bool, WifiStatusInfo, std::string)> cb);
- void SetWifiEventListener(std::function<void(const std::string& device_id, const WifiEvent&)> listener);
- void UpdateFirmwareOverWifi(const std::string& device_id, const std::string& url, const std::string& sha256, uint32_t size, std::function<void(FirmwareUpdateProgress)> progress, std::function<void(bool, std::string)> done);
- WifiNetwork 字段：ssid、rssi、secure、channel；WifiStatusInfo 字段：wifi_ready、connected、ssid、ip、rssi。
- 收到 ota.progress 时更新当前 WiFi 固件更新会话；收到 ota.done 时回调 done(true, "设备正在重启并进入新固件。")；BLE 断开且 WiFi 更新未完成时，延迟 2 秒回调 done(true, "设备正在重启并进入新固件。")。
- UpdateFirmwareOverWifi 用 SendRpc("wifi.ota.start", params, ..., 10s)，成功后等待事件。

扩展 VoiceStickCoordinator：

- 增加 void UpdateFirmwareOverWifi(const std::string& device_id, const std::string& url, const std::string& sha256, uint32_t size, progress_cb, done_cb); 直接转发给 ble_->UpdateFirmwareOverWifi。
- 在线 BLE OTA 路径保持不变。

扩展 win32_app.cc：

- 设备子菜单增加「WiFi 配网…」和「通过 WiFi 更新固件…」（只在 connected && supports_firmware_update 时可用；配网只要求 connected）。
- WiFi 配网菜单打开 WifiDialog，传入当前设备 ID。
- WiFi 更新菜单：复用 ChooseLocalFirmwareFile / ReadLocalFirmwareImage 读取并校验本地镜像；用 BCrypt 计算 SHA-256；启动 LocalHttpServer；创建 FirmwareUpdateDialog 并设置传输标签为「WiFi」；调用 coordinator_->UpdateFirmwareOverWifi；完成/失败后 Stop() 服务并 Finish。
- 新增菜单常量 kMenuWifiSetupBase = 6000、kMenuWifiFirmwareUpdateBase = 6100（各设备子项偏移与现有 5900 一致）。
- 失败提示：设备不在线 / 未连接 WiFi / 文件校验失败 / HTTP 服务启动失败 / 设备下载超时。

CMake：

- desktop/windows/CMakeLists.txt 增加 src/http_server.cc、src/wifi_dialog.cc；链接 ws2_32、iphlpapi、bcrypt。

## 验收

- Windows 打开「WiFi 配网…」能扫描到附近网络，选择并输入密码后设备连上，设备屏幕/客户端状态显示已连接 IP。
- 设备重启后自动重连上次网络（NVS 持久化）。
- 选择本地固件文件后走 WiFi 更新：Windows 显示进度，设备下载、SHA-256 校验、重启并重连，新固件版本生效。
- BLE 语音链路在 WiFi 配网/下载期间保持可用；BLE OTA 与 WiFi OTA 不能同时开始。
- 固件三套板（StickS3 / Magiclick 2P5 / C3）至少 StickS3 构建通过；Windows 构建与 core_tests 通过。

## 实现偏差记录（固件端，2026-12-08）

- 代码中不存在 voice_ble_start_advertising()；wifi_manager_init() 放在 app_main 中 ui_status_set_advertising() 之后（即 BLE 已开始广播后），WiFi 初始化失败仅 ESP_LOGW，不影响 BLE。
- wifi.changed 事件不直接从 wifi_manager 的事件任务回调 voice_ble_send_event，而是由回调把状态序列化为 JSON 后投递 APP_EVENT_WIFI_CHANGED 到 app_event_task，由 app_event_task 统一上报并 note_activity()，避免跨任务直接操作 BLE。
- wifi.scan 的阻塞扫描在独立短生命周期任务中执行（wifi_manager 内部还有扫描工作队列），不占用 app_event_task；扫描结果 JSON 生成后按 1024 字节控制上限动态裁剪，超出时丢弃 RSSI 最低的网络，而非固定 12 条。
- ESP-IDF v6.0 内置 mbedtls 4.x 已无公开的 mbedtls/sha256.h（低层 SHA-256 移入 tf-psa-crypto 私有头），因此 SHA-256 校验改用 PSA Crypto API（psa_crypto_init / psa_hash_setup / psa_hash_update / psa_hash_finish，算法 PSA_ALG_SHA_256），不再直接调用 mbedtls_sha256_*。
- 组件依赖：wifi_manager REQUIRES esp_wifi esp_netif esp_event nvs_flash esp_timer；wifi_ota REQUIRES app_update esp_http_client mbedtls voice_ble esp_system。

