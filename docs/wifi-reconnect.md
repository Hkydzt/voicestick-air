# WiFi 自动重连状态机

wifi_manager 默认使用 ESP-IDF 的 WiFi NVS 凭据（WIFI_STORAGE_FLASH）。本状态机解决的是断线后不重连的问题：

- 触发：WIFI_EVENT_STA_DISCONNECTED、15 秒连接超时、esp_wifi_set_config / esp_wifi_connect 失败。
- 退避：1s → 2s → 5s → 10s（封顶 10s）；成功后 s_retry_attempt = 0，下次断线从 1s 重新开始。
- 停止：手动断开（wifi_manager_disconnect()）把 s_retry_enabled = false 并停掉 timer；新的 connect 会重新启用并清零计数。
- 通过 s_retry_timer → WIFI_CMD_RETRY 队列回 wifi_manager_task → start_connect_attempt(s_state.ssid, s_last_password, false)。重试期间不重复发 connected 事件。
- 实现：firmware/components/wifi_manager/wifi_manager.c。
