#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*wifi_ota_progress_cb_t)(uint32_t written, uint32_t size);
typedef void (*wifi_ota_done_cb_t)(void);
typedef void (*wifi_ota_error_cb_t)(const char *code);

/* Start a WiFi firmware download. Returns ESP_ERR_INVALID_STATE when another
 * OTA (BLE or WiFi) is already active, ESP_ERR_INVALID_ARG on bad params. */
esp_err_t wifi_ota_start(const char *url, const char *sha256_hex, uint32_t expected_size,
                         wifi_ota_progress_cb_t on_progress,
                         wifi_ota_done_cb_t on_done,
                         wifi_ota_error_cb_t on_error);

bool wifi_ota_is_active(void);

#ifdef __cplusplus
}
#endif
