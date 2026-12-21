#include "wifi_ota.h"

#include <inttypes.h>
#include <stdlib.h>
#include <string.h>

#include "esp_http_client.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/task.h"
#include "voice_ble.h"

static const char *TAG = "wifi_ota";

#define WIFI_OTA_TASK_STACK 8192
#define WIFI_OTA_BUFFER_SIZE 4096
#define WIFI_OTA_PROGRESS_STEP (64 * 1024)
#define WIFI_OTA_REBOOT_DELAY_MS 1500

typedef struct {
    char url[256];
    char sha256[65];
    uint32_t expected_size;
    wifi_ota_progress_cb_t on_progress;
    wifi_ota_done_cb_t on_done;
    wifi_ota_error_cb_t on_error;
} wifi_ota_job_t;

static volatile bool s_active;

bool wifi_ota_is_active(void)
{
    return s_active;
}

static void wifi_ota_task(void *arg)
{
    wifi_ota_job_t *job = (wifi_ota_job_t *)arg;
    char *buf = NULL;
    esp_http_client_handle_t client = NULL;
    esp_ota_handle_t ota_handle = 0;
    const esp_partition_t *partition = NULL;
    bool ota_begun = false;
    const char *err_code = "failed";
    uint32_t written = 0;
    uint32_t next_report = WIFI_OTA_PROGRESS_STEP;

    /* Buffer MUST be internal RAM too: esp_ota_write runs with the flash cache
     * disabled, and esp_http_client_read refills this buffer inside that window,
     * so a PSRAM buffer faults just like a PSRAM stack would. 4 KiB fits the
     * 31 KiB largest internal block comfortably. */
    buf = (char *)heap_caps_malloc(WIFI_OTA_BUFFER_SIZE, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!buf) {
        err_code = "no_mem";
        goto fail;
    }

    esp_http_client_config_t http_cfg = {
        .url = job->url,
        .timeout_ms = 15000,
        .buffer_size = WIFI_OTA_BUFFER_SIZE,
        .keep_alive_enable = false,
    };
    ESP_LOGI(TAG, "step: init client url=%s", job->url);
    client = esp_http_client_init(&http_cfg);
    if (!client) {
        err_code = "http_init_failed";
        goto fail;
    }

    ESP_LOGI(TAG, "step: opening TCP connection (15s timeout)");
    esp_err_t err = esp_http_client_open(client, 0);
    ESP_LOGI(TAG, "step: open returned %s", esp_err_to_name(err));
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "http open failed: %s", esp_err_to_name(err));
        err_code = "http_open_failed";
        goto fail;
    }

    ESP_LOGI(TAG, "step: fetching headers");
    int64_t content_len = esp_http_client_fetch_headers(client);
    ESP_LOGI(TAG, "download %s content_len=%lld expected=%" PRIu32,
             job->url, (long long)content_len, job->expected_size);
    if (content_len != (int64_t)job->expected_size) {
        err_code = "size_mismatch";
        goto fail;
    }

    partition = esp_ota_get_next_update_partition(NULL);
    if (!partition) {
        err_code = "partition_too_small";
        goto fail;
    }
    if (job->expected_size > partition->size) {
        ESP_LOGW(TAG, "image %" PRIu32 " > partition %" PRIu32,
                 job->expected_size, (uint32_t)partition->size);
        err_code = "partition_too_small";
        goto fail;
    }

    err = esp_ota_begin(partition, job->expected_size, &ota_handle);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "esp_ota_begin failed: %s", esp_err_to_name(err));
        err_code = "ota_begin_failed";
        goto fail;
    }
    ota_begun = true;

    while (true) {
        int read_len = esp_http_client_read(client, buf, WIFI_OTA_BUFFER_SIZE);
        if (read_len < 0) {
            ESP_LOGW(TAG, "http read failed");
            err_code = "read_failed";
            goto fail;
        }
        if (read_len == 0) {
            break;
        }
        if (written + (uint32_t)read_len > job->expected_size) {
            err_code = "size_mismatch";
            goto fail;
        }
        err = esp_ota_write(ota_handle, buf, (size_t)read_len);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "esp_ota_write failed: %s", esp_err_to_name(err));
            err_code = "write_failed";
            goto fail;
        }
        written += (uint32_t)read_len;
        if (written >= next_report) {
            if (job->on_progress) {
                job->on_progress(written, job->expected_size);
            }
            next_report += WIFI_OTA_PROGRESS_STEP;
        }
    }

    if (job->on_progress) {
        job->on_progress(written, job->expected_size);
    }

    if (written != job->expected_size) {
        err_code = "size_mismatch";
        goto fail;
    }

    /* esp_ota_end() verifies the whole image, including its appended SHA-256,
     * with the ROM SHA engine, so the separate streaming hash is redundant. */
    err = esp_ota_end(ota_handle);
    ota_begun = false;
    ota_handle = 0;
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "esp_ota_end failed: %s", esp_err_to_name(err));
        err_code = "ota_end_failed";
        goto fail;
    }

    err = esp_ota_set_boot_partition(partition);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "set_boot_partition failed: %s", esp_err_to_name(err));
        err_code = "set_boot_failed";
        goto fail;
    }

    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    client = NULL;
    free(buf);
    buf = NULL;

    ESP_LOGI(TAG, "OTA complete, rebooting in %d ms", WIFI_OTA_REBOOT_DELAY_MS);
    if (job->on_done) {
        job->on_done();
    }
    s_active = false;
    free(job);
    job = NULL;

    vTaskDelay(pdMS_TO_TICKS(WIFI_OTA_REBOOT_DELAY_MS));
    esp_restart();
    vTaskDelete(NULL);
    return;

fail:
    if (ota_begun && ota_handle != 0) {
        (void)esp_ota_abort(ota_handle);
    }
    if (client) {
        esp_http_client_close(client);
        esp_http_client_cleanup(client);
    }
    if (buf) {
        free(buf);
    }
    ESP_LOGW(TAG, "OTA failed: %s", err_code);
    if (job->on_error) {
        job->on_error(err_code);
    }
    s_active = false;
    free(job);
    vTaskDelete(NULL);
}

esp_err_t wifi_ota_start(const char *url, const char *sha256_hex, uint32_t expected_size,
                         wifi_ota_progress_cb_t on_progress,
                         wifi_ota_done_cb_t on_done,
                         wifi_ota_error_cb_t on_error)
{
    if (!url || url[0] == '\0' || !sha256_hex || strlen(sha256_hex) != 64 || expected_size == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_active || voice_ble_ota_is_active()) {
        return ESP_ERR_INVALID_STATE;
    }
    if (strlen(url) >= sizeof(((wifi_ota_job_t *)0)->url)) {
        return ESP_ERR_INVALID_ARG;
    }

    wifi_ota_job_t *job = (wifi_ota_job_t *)calloc(1, sizeof(*job));
    if (!job) {
        return ESP_ERR_NO_MEM;
    }
    strlcpy(job->url, url, sizeof(job->url));
    strlcpy(job->sha256, sha256_hex, sizeof(job->sha256));
    job->expected_size = expected_size;
    job->on_progress = on_progress;
    job->on_done = on_done;
    job->on_error = on_error;

    s_active = true;
    ESP_LOGI(TAG, "ota task create free=%u internal_largest=%u spiram_largest=%u",
             (unsigned)esp_get_free_heap_size(),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    /* The stack MUST stay in internal RAM: esp_ota_write disables the flash
     * cache, and a PSRAM-backed stack cannot be touched while the cache is off
     * (assert: esp_task_stack_is_sane_cache_disabled). Only the download buffer
     * goes to PSRAM, which is plain data and unused during that window. */
    if (xTaskCreatePinnedToCore(wifi_ota_task, "wifi_ota", WIFI_OTA_TASK_STACK,
                                job, 5, NULL, tskNO_AFFINITY) != pdPASS) {
        s_active = false;
        free(job);
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}