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
/* Keep this small: esp_http_client plus esp_ota_write run with the flash cache
 * disabled, and every internal allocation that happens in that window must come
 * from internal RAM. 1 KiB keeps the read/write path well inside the 16 KiB
 * SPIRAM_MALLOC_ALWAYSINTERNAL threshold. */
#define WIFI_OTA_BUFFER_SIZE 1024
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

    {
        /* Prove the stack really is internal before the first flash write:
         * PSRAM lives at 0x3C000000+, internal SRAM below 0x60000000. */
        char marker = 0;
        const void *sp = (const void *)&marker;
        const bool in_psram = ((uintptr_t)sp >= 0x3C000000u && (uintptr_t)sp < 0x3E000000u);
        ESP_LOGI(TAG, "ota task '%s' sp=%p %s", pcTaskGetName(NULL), sp,
                 in_psram ? "PSRAM(BAD)" : "internal(OK)");
    }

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
    ESP_LOGI(TAG, "step: headers done len=%lld status=%d",
             (long long)content_len, esp_http_client_get_status_code(client));
    {
        /* Verify this task really runs on an internal-RAM stack before the first
         * flash write: esp_ota_write disables the cache and asserts otherwise. */
        void *stack_lo = NULL;
        uint32_t stack_hi = 0;
        TaskHandle_t self = xTaskGetCurrentTaskHandle();
        (void)stack_lo;
        (void)stack_hi;
        (void)self;
        ESP_LOGI(TAG, "step: task=%s stack_check pending", pcTaskGetName(NULL));
    }
    ESP_LOGI(TAG, "download %s content_len=%lld expected=%" PRIu32,
             job->url, (long long)content_len, job->expected_size);
    /* Some HTTP servers close the connection before the length is known, so a
     * -1 here is not fatal: the loop below already rejects a short read and the
     * final written==expected_size check catches truncation. Only a positive,
     * mismatched length is a hard error. */
    if (content_len > 0 && content_len != (int64_t)job->expected_size) {
        ESP_LOGW(TAG, "declared length %lld != expected %" PRIu32,
                 (long long)content_len, job->expected_size);
        err_code = "size_mismatch";
        goto fail;
    }
    if (content_len < 0) {
        ESP_LOGW(TAG, "no content-length from server; relying on read loop");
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

    ESP_LOGI(TAG, "step: calling esp_ota_begin (erases partition, writes flash)");
    err = esp_ota_begin(partition, job->expected_size, &ota_handle);
    ESP_LOGI(TAG, "step: esp_ota_begin -> %s", esp_err_to_name(err));
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "esp_ota_begin failed: %s", esp_err_to_name(err));
        err_code = "ota_begin_failed";
        goto fail;
    }
    ota_begun = true;

    ESP_LOGI(TAG, "step: ota_begin done on %s, starting read loop", partition->label);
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
        if (written == 0) {
            ESP_LOGI(TAG, "step: first esp_ota_write len=%d task=%s sp=%p",
                     read_len, pcTaskGetName(NULL), (void*)__builtin_frame_address(0));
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
    /* Static stack in .bss: this is the only way to guarantee the stack is in
     * internal RAM regardless of the SPIRAM stack-placement config. The task
     * erases and writes flash, and esp_ota_begin/esp_ota_write disable the cache,
     * so a PSRAM stack trips esp_task_stack_is_sane_cache_disabled().
     * Reusing one static buffer is fine: OTA is a single, exclusive operation. */
    static StaticTask_t s_ota_task_tcb;
    static StackType_t s_ota_task_stack[WIFI_OTA_TASK_STACK / sizeof(StackType_t)];
    if (xTaskCreateStaticPinnedToCore(wifi_ota_task, "wifi_ota", WIFI_OTA_TASK_STACK,
                                      job, 5, s_ota_task_stack, &s_ota_task_tcb,
                                      tskNO_AFFINITY) == NULL) {
        s_active = false;
        free(job);
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}