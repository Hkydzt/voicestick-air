#include "board.h"

__attribute__((weak)) esp_err_t board_speaker_play_boot(void)
{
    return ESP_ERR_NOT_SUPPORTED;
}

__attribute__((weak)) esp_err_t board_speaker_play_record_start(void)
{
    return ESP_ERR_NOT_SUPPORTED;
}

__attribute__((weak)) esp_err_t board_speaker_play_record_stop(void)
{
    return ESP_ERR_NOT_SUPPORTED;
}

__attribute__((weak)) esp_err_t board_speaker_play_cue(uint8_t kind)
{
    (void)kind;
    return ESP_ERR_NOT_SUPPORTED;
}

__attribute__((weak)) esp_err_t board_speaker_set_cue_volume(uint8_t percent)
{
    (void)percent;
    return ESP_ERR_NOT_SUPPORTED;
}

__attribute__((weak)) void board_battery_set_busy(bool busy)
{
    (void)busy;
}

__attribute__((weak)) bool board_power_key_pressed(void)
{
    return false;
}

__attribute__((weak)) esp_err_t board_power_off(void)
{
    return ESP_ERR_NOT_SUPPORTED;
}
