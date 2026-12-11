#pragma once

#include "driver/i2c_master.h"
#include "driver/i2s_std.h"

typedef struct {
    i2c_port_num_t i2c_port;
    i2c_master_bus_handle_t bus;
    int i2s_port;
    i2s_std_gpio_config_t pins;
    float gain_db;
    esp_err_t (*speaker_enable)(bool enable);
} es8311_input_board_t;

es8311_input_board_t board_es8311_input_config(void);

/* Plays the short boot chime on boards whose ES8311 output is wired to a speaker. */
esp_err_t es8311_input_play_boot(void);
/* Play 16-bit stereo interleaved PCM (blocking). For future sound effects. */
esp_err_t es8311_input_play_pcm(const int16_t *pcm, size_t frames, uint32_t sample_rate);
/* Short record start/stop cues (rising / falling two-note). */
esp_err_t es8311_input_play_record_start(void);
esp_err_t es8311_input_play_record_stop(void);
/* Generic short cue dispatcher (1 mouse_on,2 mouse_off,3 calibrated,4 shake_ok,5 shake_empty,6 error). */
esp_err_t es8311_input_play_cue(uint8_t kind);
/* Set cue volume 0..100 (0 = mute). */
esp_err_t es8311_input_set_cue_volume(uint8_t percent);
