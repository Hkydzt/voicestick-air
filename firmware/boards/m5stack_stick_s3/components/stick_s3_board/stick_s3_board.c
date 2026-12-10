#include "stick_s3_board.h"

#include "driver/i2c_master.h"
#include "driver/gpio.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "stick_s3_board";
static i2c_master_bus_handle_t s_i2c_bus;
static i2c_master_dev_handle_t s_pmic_dev;

#define STICK_S3_I2C_FREQ_HZ 100000
#define M5PM1_PROBE_ATTEMPTS 3
#define M5PM1_PROBE_RETRY_DELAY_MS 10

#define M5PM1_ADDR 0x6e
#define M5PM1_REG_DEVICE_ID 0x00
#define M5PM1_REG_PWR_CFG 0x06
#define M5PM1_REG_HOLD_CFG 0x07
#define M5PM1_REG_I2C_CFG 0x09
#define M5PM1_REG_GPIO_MODE 0x10
#define M5PM1_REG_GPIO_OUT 0x11
#define M5PM1_REG_GPIO_IN 0x12
#define M5PM1_REG_GPIO_DRV 0x13
#define M5PM1_REG_GPIO_FUNC0 0x16
#define M5PM1_REG_BAT_L 0x22
#define M5PM1_REG_VIN_L 0x24
#define M5PM1_REG_IRQ_STATUS1 0x40
#define M5PM1_REG_IRQ_STATUS2 0x41
#define M5PM1_REG_IRQ_STATUS3 0x42
#define M5PM1_REG_IRQ_MASK1 0x43
#define M5PM1_REG_IRQ_MASK2 0x44
#define M5PM1_REG_IRQ_MASK3 0x45

#define M5PM1_PWR_CFG_CHG_EN BIT(0)
#define M5PM1_PWR_CFG_LDO_EN BIT(2)
#define M5PM1_PWR_CFG_LED_CTRL BIT(4)
#define M5PM1_HOLD_CFG_LDO_HOLD BIT(5)
#define M5PM1_GPIO2_L3B_POWER_EN BIT(2)
#define M5PM1_GPIO3_SPK_EN BIT(3)
#define M5PM1_GPIO_FUNC_MASK(pin) (0x03 << ((pin) * 2))
#define M5PM1_GPIO_FUNC_GPIO(pin) (0x00 << ((pin) * 2))
#define M5PM1_GPIO_FUNC_IRQ(pin)  (0x01 << ((pin) * 2))
#define M5PM1_IRQ_SYS_5VIN_INSERT BIT(0)
#define M5PM1_IRQ_SYS_5VIN_REMOVE BIT(1)
#define M5PM1_REG_SYS_CMD 0x0C
#define M5PM1_REG_BTN_STATUS 0x48
#define M5PM1_REG_BTN_CFG_1 0x49
#define M5PM1_SYS_CMD_KEY 0xA0
#define M5PM1_SYS_CMD_SHUTDOWN 0x01
#define M5PM1_BTN_CFG1_SINGLE_RST_DIS BIT(0)
#define M5PM1_BTN_CFG1_DL_LOCK BIT(7)

/* Battery state-of-charge estimation. StickS3's PMIC only exposes battery
 * voltage, so this is still an estimate; the filtering below keeps it from
 * jumping with load and charging voltage. */
#define BATTERY_SAMPLE_COUNT 9
#define BATTERY_SAMPLE_INTERVAL_MS 5
#define BATTERY_HISTORY_SIZE 5
#define BATTERY_FULL_MV 4150
#define BATTERY_FULL_RELEASE_MV 4080
#define BATTERY_LEVEL_HYSTERESIS 2
/* Only trust a voltage reading when the pack is at rest and the sample spread is
 * small; otherwise hold the last value. Asymmetric steps keep it from jumping:
 * it may drop by a little, but only rise when clearly warranted. */
#define BATTERY_STABLE_SPREAD_MV 25
/* Bound the change in BOTH directions per update so plug/unplug or a load/rest
 * transition never makes the shown percentage jump; it eases by at most this
 * many points per reading. */
#define BATTERY_MAX_STEP_PER_UPDATE 2
/* While USB is attached the charger raises the terminal voltage, so raw
 * voltage is not a usable state-of-charge signal. Advance a conservative
 * time-based estimate instead, at roughly 1% per minute for a small LiPo. */
#define BATTERY_CHARGE_PERCENT_INTERVAL_US (60 * 1000000LL)

typedef struct {
    int voltage_mv;
    int percent;
} battery_soc_point_t;

/* Approximate single-cell LiPo open-circuit voltage curve. The old linear
 * 3.30-4.15 V mapping over-reported the middle of the discharge curve. */
static const battery_soc_point_t s_battery_soc_curve[] = {
    {4150, 100},
    {4100, 95},
    {4050, 90},
    {4000, 85},
    {3950, 76},
    {3900, 67},
    {3850, 57},
    {3800, 47},
    {3750, 35},
    {3700, 25},
    {3650, 15},
    {3600, 8},
    {3500, 3},
    {3400, 0},
};

static int s_battery_history[BATTERY_HISTORY_SIZE];
static size_t s_battery_history_count;
static size_t s_battery_history_next;
static int s_battery_percent;
static bool s_battery_initialized;
static bool s_battery_busy;
static bool s_battery_full_latched;
static bool s_battery_external_power;
static int64_t s_battery_charge_started_us;
static int s_battery_charge_estimate_percent;

static bool read_active_low_button(gpio_num_t pin)
{
    return gpio_get_level(pin) == 0;
}

static esp_err_t pmic_read_reg(uint8_t reg, uint8_t *value)
{
    return i2c_master_transmit_receive(s_pmic_dev, &reg, 1, value, 1, 100);
}

static esp_err_t pmic_read_regs(uint8_t reg, uint8_t *data, size_t len)
{
    return i2c_master_transmit_receive(s_pmic_dev, &reg, 1, data, len, 100);
}

static esp_err_t pmic_write_reg(uint8_t reg, uint8_t value)
{
    const uint8_t data[] = {reg, value};
    return i2c_master_transmit(s_pmic_dev, data, sizeof(data), 100);
}

static esp_err_t pmic_update_reg(uint8_t reg, uint8_t clear_mask, uint8_t set_mask)
{
    uint8_t value = 0;
    esp_err_t err = pmic_read_reg(reg, &value);
    if (err != ESP_OK) {
        return err;
    }

    value &= ~clear_mask;
    value |= set_mask;
    return pmic_write_reg(reg, value);
}

static esp_err_t pmic_clear_irq_reg(uint8_t reg, uint8_t *status)
{
    uint8_t value = 0;
    esp_err_t err = pmic_read_reg(reg, &value);
    if (err != ESP_OK) {
        return err;
    }

    if (status) {
        *status = value;
    }

    return pmic_write_reg(reg, value ? (uint8_t)~value : 0x00);
}

static esp_err_t init_i2c(uint8_t *device_id)
{
    const i2c_master_bus_config_t bus_config = {
        .i2c_port = STICK_S3_I2C_PORT,
        .sda_io_num = STICK_S3_PIN_I2C_SDA,
        .scl_io_num = STICK_S3_PIN_I2C_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    i2c_master_bus_handle_t bus;
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&bus_config, &bus), TAG, "create I2C bus");

    const i2c_device_config_t dev_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = M5PM1_ADDR,
        .scl_speed_hz = STICK_S3_I2C_FREQ_HZ,
    };
    i2c_master_dev_handle_t pmic;
    esp_err_t err = i2c_master_bus_add_device(bus, &dev_config, &pmic);
    if (err != ESP_OK) {
        ESP_RETURN_ON_ERROR(i2c_del_master_bus(bus), TAG, "delete I2C bus");
        return err;
    }

    const uint8_t reg = M5PM1_REG_DEVICE_ID;
    for (int attempt = 1; attempt <= M5PM1_PROBE_ATTEMPTS; ++attempt) {
        // The first access may only wake the M5PM1 if it was in I2C idle sleep.
        err = i2c_master_transmit_receive(pmic, &reg, 1, device_id, 1, 100);
        if (err == ESP_OK) {
            s_i2c_bus = bus;
            s_pmic_dev = pmic;
            ESP_LOGI(TAG, "I2C probe port %d sda=%d scl=%d -> ok id=0x%02x (attempt %d)",
                     STICK_S3_I2C_PORT, STICK_S3_PIN_I2C_SDA, STICK_S3_PIN_I2C_SCL,
                     *device_id, attempt);
            return ESP_OK;
        }
        if (attempt == M5PM1_PROBE_ATTEMPTS ||
            (err != ESP_ERR_INVALID_RESPONSE && err != ESP_ERR_TIMEOUT)) {
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(M5PM1_PROBE_RETRY_DELAY_MS));
    }

    ESP_LOGW(TAG, "M5PM1 probe at 0x%02x failed: %s", M5PM1_ADDR, esp_err_to_name(err));
    ESP_RETURN_ON_ERROR(i2c_master_bus_rm_device(pmic), TAG, "remove M5PM1 from I2C bus");
    ESP_RETURN_ON_ERROR(i2c_del_master_bus(bus), TAG, "delete I2C bus");
    return err;
}

static void init_pmic(uint8_t device_id)
{
    uint8_t pwr_cfg = 0;
    uint8_t hold_cfg = 0;
    esp_err_t err = pmic_read_reg(M5PM1_REG_PWR_CFG, &pwr_cfg);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "read PMIC power config failed: %s", esp_err_to_name(err));
        return;
    }

    err = pmic_read_reg(M5PM1_REG_HOLD_CFG, &hold_cfg);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "read PMIC hold config failed: %s", esp_err_to_name(err));
        return;
    }

    const uint8_t new_pwr_cfg = (pwr_cfg | M5PM1_PWR_CFG_CHG_EN | M5PM1_PWR_CFG_LDO_EN) &
                                ~M5PM1_PWR_CFG_LED_CTRL;
    const uint8_t new_hold_cfg = hold_cfg | M5PM1_HOLD_CFG_LDO_HOLD;

    ESP_ERROR_CHECK_WITHOUT_ABORT(pmic_write_reg(M5PM1_REG_PWR_CFG, new_pwr_cfg));
    ESP_ERROR_CHECK_WITHOUT_ABORT(pmic_write_reg(M5PM1_REG_HOLD_CFG, new_hold_cfg));
    ESP_ERROR_CHECK_WITHOUT_ABORT(pmic_update_reg(M5PM1_REG_GPIO_FUNC0,
                                                  M5PM1_GPIO2_L3B_POWER_EN, 0));
    ESP_ERROR_CHECK_WITHOUT_ABORT(pmic_update_reg(M5PM1_REG_GPIO_MODE,
                                                  0, M5PM1_GPIO2_L3B_POWER_EN));
    ESP_ERROR_CHECK_WITHOUT_ABORT(pmic_update_reg(M5PM1_REG_GPIO_DRV,
                                                  M5PM1_GPIO2_L3B_POWER_EN, 0));
    ESP_ERROR_CHECK_WITHOUT_ABORT(pmic_update_reg(M5PM1_REG_GPIO_OUT,
                                                  0, M5PM1_GPIO2_L3B_POWER_EN));
    ESP_ERROR_CHECK_WITHOUT_ABORT(pmic_write_reg(M5PM1_REG_I2C_CFG, 0x00));
    ESP_ERROR_CHECK_WITHOUT_ABORT(pmic_update_reg(M5PM1_REG_GPIO_FUNC0, BIT(0), 0));
    ESP_ERROR_CHECK_WITHOUT_ABORT(pmic_update_reg(M5PM1_REG_GPIO_MODE, BIT(0), 0));
    ESP_ERROR_CHECK_WITHOUT_ABORT(pmic_write_reg(M5PM1_REG_IRQ_MASK1, 0x1F));
    ESP_ERROR_CHECK_WITHOUT_ABORT(pmic_write_reg(M5PM1_REG_IRQ_MASK3, 0x07));
    ESP_ERROR_CHECK_WITHOUT_ABORT(pmic_write_reg(M5PM1_REG_IRQ_STATUS1, 0x00));
    ESP_ERROR_CHECK_WITHOUT_ABORT(pmic_write_reg(M5PM1_REG_IRQ_STATUS2, 0x00));
    ESP_ERROR_CHECK_WITHOUT_ABORT(pmic_write_reg(M5PM1_REG_IRQ_STATUS3, 0x00));
    /* Disable PMIC single-click reset so a short power-key tap does not reboot;
     * firmware handles power-off on a long press. */
    ESP_ERROR_CHECK_WITHOUT_ABORT(pmic_update_reg(M5PM1_REG_BTN_CFG_1, 0,
                                                  M5PM1_BTN_CFG1_SINGLE_RST_DIS));
    /* Lock out the PMIC hardware "long-press -> download mode" so the power key
     * performs a clean shutdown instead of dropping into the ROM bootloader.
     * DL_LOCK (bit7) stays latched until a power cycle; USB-JTAG flashing and
     * OTA are unaffected (they do not rely on the power-button path). */
    ESP_ERROR_CHECK_WITHOUT_ABORT(pmic_update_reg(M5PM1_REG_BTN_CFG_1,
                                                   M5PM1_BTN_CFG1_DL_LOCK,
                                                   M5PM1_BTN_CFG1_DL_LOCK));
    ESP_ERROR_CHECK_WITHOUT_ABORT(pmic_write_reg(M5PM1_REG_IRQ_MASK2,
                                                 0x3F & ~(M5PM1_IRQ_SYS_5VIN_INSERT |
                                                          M5PM1_IRQ_SYS_5VIN_REMOVE)));
    ESP_ERROR_CHECK_WITHOUT_ABORT(pmic_update_reg(M5PM1_REG_GPIO_FUNC0,
                                                  M5PM1_GPIO_FUNC_MASK(1),
                                                  M5PM1_GPIO_FUNC_IRQ(1)));

    ESP_ERROR_CHECK_WITHOUT_ABORT(pmic_update_reg(M5PM1_REG_GPIO_FUNC0,
                                                  M5PM1_GPIO3_SPK_EN, 0));
    ESP_ERROR_CHECK_WITHOUT_ABORT(pmic_update_reg(M5PM1_REG_GPIO_MODE,
                                                  0, M5PM1_GPIO3_SPK_EN));
    ESP_ERROR_CHECK_WITHOUT_ABORT(pmic_update_reg(M5PM1_REG_GPIO_DRV,
                                                  M5PM1_GPIO3_SPK_EN, 0));
    ESP_ERROR_CHECK_WITHOUT_ABORT(pmic_update_reg(M5PM1_REG_GPIO_OUT,
                                                  M5PM1_GPIO3_SPK_EN, 0));

    ESP_LOGI(TAG, "M5PM1 id=0x%02x pwr=0x%02x->0x%02x hold=0x%02x->0x%02x l3b_power=on",
             device_id, pwr_cfg, new_pwr_cfg, hold_cfg, new_hold_cfg);
}

esp_err_t stick_s3_board_init(void)
{
    uint8_t device_id = 0;
    esp_err_t err = init_i2c(&device_id);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "I2C init failed: %s", esp_err_to_name(err));
    } else {
        init_pmic(device_id);
    }

    const gpio_config_t button_config = {
        .pin_bit_mask = (1ULL << STICK_S3_PIN_BUTTON_FRONT) |
                        (1ULL << STICK_S3_PIN_BUTTON_SIDE),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    return gpio_config(&button_config);
}

bool stick_s3_front_button_pressed(void)
{
    return read_active_low_button(STICK_S3_PIN_BUTTON_FRONT);
}

i2c_master_bus_handle_t stick_s3_board_i2c_bus(void)
{
    return s_i2c_bus;
}

esp_err_t stick_s3_board_battery_voltage_mv(int *voltage_mv)
{
    if (!voltage_mv) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_pmic_dev) {
        return ESP_ERR_INVALID_STATE;
    }

    uint8_t data[2] = {0};
    esp_err_t err = pmic_read_regs(M5PM1_REG_BAT_L, data, sizeof(data));
    if (err != ESP_OK) {
        return err;
    }

    *voltage_mv = (data[1] << 8) | data[0];
    return *voltage_mv > 0 ? ESP_OK : ESP_FAIL;
}

esp_err_t stick_s3_board_vbus_voltage_mv(int *voltage_mv)
{
    if (!voltage_mv) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_pmic_dev) {
        return ESP_ERR_INVALID_STATE;
    }

    uint8_t data[2] = {0};
    esp_err_t err = pmic_read_regs(M5PM1_REG_VIN_L, data, sizeof(data));
    if (err != ESP_OK) {
        return err;
    }

    *voltage_mv = (data[1] << 8) | data[0];
    return ESP_OK;
}

static int battery_percent_from_voltage(int voltage_mv)
{
    const size_t point_count = sizeof(s_battery_soc_curve) / sizeof(s_battery_soc_curve[0]);
    if (voltage_mv >= s_battery_soc_curve[0].voltage_mv) {
        return s_battery_soc_curve[0].percent;
    }

    for (size_t i = 0; i + 1 < point_count; ++i) {
        const battery_soc_point_t *hi = &s_battery_soc_curve[i];
        const battery_soc_point_t *lo = &s_battery_soc_curve[i + 1];
        if (voltage_mv >= lo->voltage_mv) {
            const int span_mv = hi->voltage_mv - lo->voltage_mv;
            const int span_percent = hi->percent - lo->percent;
            return lo->percent + (voltage_mv - lo->voltage_mv) * span_percent / span_mv;
        }
    }
    return 0;
}

void stick_s3_board_battery_set_busy(bool busy)
{
    s_battery_busy = busy;
}

static void battery_history_reset(int percent)
{
    for (size_t i = 0; i < BATTERY_HISTORY_SIZE; ++i) {
        s_battery_history[i] = percent;
    }
    s_battery_history_count = BATTERY_HISTORY_SIZE;
    s_battery_history_next = 0;
}

static void battery_history_push(int percent)
{
    if (s_battery_history_count < BATTERY_HISTORY_SIZE) {
        s_battery_history[s_battery_history_count++] = percent;
        return;
    }

    s_battery_history[s_battery_history_next] = percent;
    s_battery_history_next = (s_battery_history_next + 1) % BATTERY_HISTORY_SIZE;
}

static int battery_history_median(void)
{
    int values[BATTERY_HISTORY_SIZE];
    const size_t count = s_battery_history_count;
    for (size_t i = 0; i < count; ++i) {
        values[i] = s_battery_history[i];
    }

    for (size_t i = 1; i < count; ++i) {
        const int value = values[i];
        size_t j = i;
        while (j > 0 && values[j - 1] > value) {
            values[j] = values[j - 1];
            --j;
        }
        values[j] = value;
    }
    return values[count / 2];
}

static esp_err_t read_battery_voltage_median(int *voltage_mv, int *spread_mv)
{
    int samples[BATTERY_SAMPLE_COUNT];
    size_t count = 0;

    for (size_t i = 0; i < BATTERY_SAMPLE_COUNT; ++i) {
        int sample_mv = 0;
        if (stick_s3_board_battery_voltage_mv(&sample_mv) == ESP_OK) {
            samples[count++] = sample_mv;
        }
        if (i + 1 < BATTERY_SAMPLE_COUNT) {
            vTaskDelay(pdMS_TO_TICKS(BATTERY_SAMPLE_INTERVAL_MS));
        }
    }

    if (count == 0) {
        return ESP_FAIL;
    }

    for (size_t i = 1; i < count; ++i) {
        const int value = samples[i];
        size_t j = i;
        while (j > 0 && samples[j - 1] > value) {
            samples[j] = samples[j - 1];
            --j;
        }
        samples[j] = value;
    }

    *voltage_mv = samples[count / 2];
    if (spread_mv) {
        *spread_mv = samples[count - 1] - samples[0];
    }
    return ESP_OK;
}

esp_err_t stick_s3_board_battery_level(int *level_percent)
{
    if (!level_percent) {
        return ESP_ERR_INVALID_ARG;
    }

    int voltage_mv = 0;
    int voltage_spread_mv = 0;
    esp_err_t err = read_battery_voltage_median(&voltage_mv, &voltage_spread_mv);
    if (err != ESP_OK) {
        return err;
    }

    bool charging = false;
    bool usb_powered = false;
    const bool charging_read_ok = stick_s3_board_battery_charging(&charging) == ESP_OK;
    const bool usb_read_ok = stick_s3_board_usb_powered(&usb_powered) == ESP_OK;
    if (!charging_read_ok) {
        charging = false;
    }
    if (!usb_read_ok) {
        usb_powered = false;
    }
    /* USB presence is stable; CHG_STAT can pulse while the charger tops up.
     * Use CHG_STAT only as a fallback when the VBUS reading itself failed. */
    const bool external_power = usb_read_ok ? usb_powered : charging;
    const int raw_percent = battery_percent_from_voltage(voltage_mv);
    const int64_t now_us = esp_timer_get_time();

    if (!s_battery_initialized) {
        s_battery_percent = raw_percent;
        s_battery_full_latched = external_power && !charging &&
                                 voltage_mv >= BATTERY_FULL_MV && raw_percent >= 95;
        if (s_battery_full_latched) {
            s_battery_percent = 100;
        }
        s_battery_external_power = external_power;
        s_battery_charge_started_us = now_us;
        s_battery_charge_estimate_percent = s_battery_percent;
        battery_history_reset(s_battery_percent);
        s_battery_initialized = true;
        ESP_LOGI(TAG, "battery init %d mV -> %d%% charging=%d usb=%d",
                 voltage_mv, s_battery_percent, charging, usb_powered);
        *level_percent = s_battery_percent;
        return ESP_OK;
    }

    const bool external_power_changed = external_power != s_battery_external_power;
    s_battery_external_power = external_power;

    if (external_power) {
        if (external_power_changed || s_battery_charge_started_us == 0) {
            s_battery_charge_started_us = now_us;
            s_battery_charge_estimate_percent = s_battery_percent;
        }

        /* Only latch 100% when we are already essentially full -- a momentary
         * "not charging" pulse from a charger mid-cycle must not jump us to 100. */
        if (!charging && usb_powered && voltage_mv >= BATTERY_FULL_MV &&
            s_battery_percent >= 95) {
            s_battery_full_latched = true;
        }
        if (s_battery_full_latched) {
            s_battery_percent = 100;
            s_battery_charge_estimate_percent = 100;
        } else {
            int64_t elapsed_us = now_us - s_battery_charge_started_us;
            if (elapsed_us < 0) {
                elapsed_us = 0;
            }
            const int charge_steps =
                (int)(elapsed_us / BATTERY_CHARGE_PERCENT_INTERVAL_US);
            int estimate = s_battery_charge_estimate_percent + charge_steps;
            if (estimate > 99) {
                estimate = 99;
            }
            if (estimate > s_battery_percent) {
                s_battery_percent = estimate;
            }
        }
    } else {
        const bool at_rest = !s_battery_busy && voltage_spread_mv <= BATTERY_STABLE_SPREAD_MV;
        if (external_power_changed) {
            /* Do not snap to a fresh voltage reading on USB removal: the charging
             * estimate and the real OCV differ, so snapping is what makes the
             * number jump. Keep the shown value and let the bounded easing below
             * walk it toward the true reading. */
            s_battery_full_latched = false;
            s_battery_charge_started_us = 0;
            s_battery_charge_estimate_percent = s_battery_percent;
            battery_history_reset(s_battery_percent);
        }
        if (at_rest) {
            battery_history_push(raw_percent);
            const int target = battery_history_median();
            int next = s_battery_percent;
            if (target > next) {
                next = (target - next > BATTERY_MAX_STEP_PER_UPDATE)
                           ? next + BATTERY_MAX_STEP_PER_UPDATE : target;
            } else if (target < next) {
                next = (next - target > BATTERY_MAX_STEP_PER_UPDATE)
                           ? next - BATTERY_MAX_STEP_PER_UPDATE : target;
            }
            s_battery_percent = next;
        }
        /* Busy or noisy (load active): hold the last value, do not update. */
    }

    ESP_LOGD(TAG, "battery %d mV raw=%d -> %d%% ext=%d charging=%d usb=%d",
             voltage_mv, raw_percent, s_battery_percent, external_power, charging, usb_powered);
    *level_percent = s_battery_percent;
    return ESP_OK;
}

esp_err_t stick_s3_board_battery_charging(bool *charging)
{
    if (!charging) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_pmic_dev) {
        return ESP_ERR_INVALID_STATE;
    }

    uint8_t gpio_in = 0;
    esp_err_t err = pmic_read_reg(M5PM1_REG_GPIO_IN, &gpio_in);
    if (err != ESP_OK) {
        return err;
    }

    *charging = (gpio_in & BIT(0)) == 0;
    return ESP_OK;
}

esp_err_t stick_s3_board_usb_powered(bool *usb_powered)
{
    if (!usb_powered) {
        return ESP_ERR_INVALID_ARG;
    }

    int voltage_mv = 0;
    esp_err_t err = stick_s3_board_vbus_voltage_mv(&voltage_mv);
    if (err != ESP_OK) {
        return err;
    }

    *usb_powered = voltage_mv > 4500;
    return ESP_OK;
}

esp_err_t stick_s3_board_clear_power_irqs(uint8_t *sys_status)
{
    if (!s_pmic_dev) {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t err = pmic_clear_irq_reg(M5PM1_REG_IRQ_STATUS2, sys_status);
    if (err != ESP_OK) {
        return err;
    }

    ESP_ERROR_CHECK_WITHOUT_ABORT(pmic_write_reg(M5PM1_REG_IRQ_STATUS1, 0x00));
    ESP_ERROR_CHECK_WITHOUT_ABORT(pmic_write_reg(M5PM1_REG_IRQ_STATUS3, 0x00));
    return ESP_OK;
}

esp_err_t stick_s3_board_speaker_enable(bool enable)
{
    if (!s_pmic_dev) {
        return ESP_ERR_INVALID_STATE;
    }

    ESP_RETURN_ON_ERROR(pmic_update_reg(M5PM1_REG_GPIO_FUNC0, M5PM1_GPIO3_SPK_EN, 0),
                        TAG, "configure speaker GPIO function");
    ESP_RETURN_ON_ERROR(pmic_update_reg(M5PM1_REG_GPIO_MODE, 0, M5PM1_GPIO3_SPK_EN),
                        TAG, "configure speaker GPIO direction");
    ESP_RETURN_ON_ERROR(pmic_update_reg(M5PM1_REG_GPIO_DRV, M5PM1_GPIO3_SPK_EN, 0),
                        TAG, "configure speaker GPIO drive");
    return pmic_update_reg(M5PM1_REG_GPIO_OUT,
                           M5PM1_GPIO3_SPK_EN,
                           enable ? M5PM1_GPIO3_SPK_EN : 0);
}

void stick_s3_board_prepare_deep_sleep(void)
{
    if (!s_pmic_dev) {
        return;
    }

    ESP_ERROR_CHECK_WITHOUT_ABORT(pmic_update_reg(M5PM1_REG_GPIO_OUT,
                                                  M5PM1_GPIO3_SPK_EN | M5PM1_GPIO2_L3B_POWER_EN, 0));
    ESP_ERROR_CHECK_WITHOUT_ABORT(pmic_update_reg(M5PM1_REG_GPIO_DRV,
                                                  M5PM1_GPIO3_SPK_EN | M5PM1_GPIO2_L3B_POWER_EN, 0));
}

bool stick_s3_board_power_key_pressed(void)
{
    if (!s_pmic_dev) {
        return false;
    }
    uint8_t status = 0;
    if (pmic_read_reg(M5PM1_REG_BTN_STATUS, &status) != ESP_OK) {
        return false;
    }
    return (status & 0x01) != 0;  /* BTN_STATE: 0=release, 1=pressed */
}

esp_err_t stick_s3_board_power_off(void)
{
    if (!s_pmic_dev) {
        return ESP_ERR_INVALID_STATE;
    }
    return pmic_write_reg(M5PM1_REG_SYS_CMD,
                          (uint8_t)(M5PM1_SYS_CMD_KEY | M5PM1_SYS_CMD_SHUTDOWN));
}

bool stick_s3_side_button_pressed(void)
{
    return read_active_low_button(STICK_S3_PIN_BUTTON_SIDE);
}
