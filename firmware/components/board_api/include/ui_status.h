#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

esp_err_t ui_status_init(void);
esp_err_t ui_status_set_brightness(uint8_t brightness);
void ui_status_prepare_deep_sleep(void);
void ui_status_set_device_name(const char *device_name);
void ui_status_set_advertising(void);
void ui_status_set_pairing(const char *device_name);
void ui_status_flash_connected(void);
void ui_status_set_idle_hint(const char *hint);
/* Live tilt for the center "gyroscope" dot (units of g; gravity rests on +Y). */
void ui_status_set_attitude(float ax_g, float ay_g);
/* Side-key tilt scale: signed degrees from the press-time baseline, -90..+90.
 * Shows the horizontal ruler (three marks each side) and hides the orbit dot. */
void ui_status_set_tilt_scale(float angle_degrees);
void ui_status_clear_tilt_scale(void);
/* Pause all continuous LVGL animation and freeze the tick so the chip can
 * light-sleep while the screen is off; false resumes normal rendering. */
void ui_status_set_screen_asleep(bool asleep);
/* Start the boot animation (call it when the boot sound actually begins, so the
 * two stay in sync). create_status_ui() no longer auto-starts it. */
void ui_status_start_boot_animation(void);
/* Hide the boot layer immediately on deep-sleep wake; no animation/audio. */
void ui_status_skip_boot_animation(void);
void ui_status_set_idle(void);
/* Mouse-like focus mode screen (double-click primary to toggle). */
void ui_status_set_mouse_mode(bool on);
/* While the air-mouse is calibrating, show a "hold still" hint. */
void ui_status_set_mouse_calibrating(bool calibrating);
/* Normal-mode wheel UI. */
void ui_status_set_wheel_mode(bool on);
void ui_status_set_wheel_calibrating(bool calibrating);
/* Live normalized tilt for the wheel page: -1 = top, +1 = bottom. */
void ui_status_set_wheel_tilt(float tilt);
/* Agent completion alert; icon is 32x32 RGB565 (2048 bytes) copied into RAM. */
void ui_status_set_agent(const char *agent, const char *title, const char *message,
                         int index, int count, const uint16_t *icon_rgb565);
void ui_status_clear_agent(void);
void ui_status_set_idle_dimmed(bool dimmed);
const char *ui_status_output_kind(void);
void ui_status_set_output(uint32_t rgb, uint32_t period_ms, bool low_battery_hint, const char *title, const char *text, const char *icon);
void ui_status_set_recording(uint32_t session_id);
void ui_status_set_battery(int level_percent, bool charging, bool usb_powered);
/* Live estimated current shown as small text under the top bar. */
void ui_status_set_power_ma(int est_ma);
/* WiFi link indicator in the top bar (green = connected, dim = not). */
void ui_status_set_wifi_connected(bool connected);
void ui_status_set_partial_text(const char *text);
void ui_status_set_ota_progress(uint32_t written, uint32_t size);
void ui_status_set_ota_rebooting(void);
void ui_status_set_error(const char *message);
