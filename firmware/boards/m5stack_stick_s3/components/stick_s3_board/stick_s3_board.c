#include "stick_s3_board.h"

#include "driver/i2c_master.h"
#include "driver/gpio.h"
#include "esp_check.h"
#include "esp_log.h"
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

#define M5PM1_PWR_CFG_LDO_EN BIT(2)
#define M5PM1_PWR_CFG_LED_CTRL BIT(4)
#define M5PM1_HOLD_CFG_LDO_HOLD BIT(5)
#define M5PM1_GPIO2_L3B_POWER_EN BIT(2)
#define M5PM1_GPIO_FUNC_MASK(pin) (0x03 << ((pin) * 2))
#define M5PM1_GPIO_FUNC_GPIO(pin) (0x00 << ((pin) * 2))
#define M5PM1_GPIO_FUNC_IRQ(pin)  (0x01 << ((pin) * 2))
#define M5PM1_IRQ_SYS_5VIN_INSERT BIT(0)
#define M5PM1_IRQ_SYS_5VIN_REMOVE BIT(1)

/* Battery state-of-charge estimation. StickS3's PMIC only exposes battery
 * voltage, so this is still an estimate; the filtering below keeps it from
 * jumping with load and charging voltage. */
#define BATTERY_SAMPLE_COUNT 9
#define BATTERY_SAMPLE_INTERVAL_MS 5
#define BATTERY_HISTORY_SIZE 5
#define BATTERY_FULL_MV 4150
#define BATTERY_FULL_RELEASE_MV 4080
#define BATTERY_LEVEL_HYSTERESIS 2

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
static bool s_battery_full_latched;
static bool s_battery_external_power;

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

    const uint8_t new_pwr_cfg = (pwr_cfg | M5PM1_PWR_CFG_LDO_EN) & ~M5PM1_PWR_CFG_LED_CTRL;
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
    ESP_ERROR_CHECK_WITHOUT_ABORT(pmic_write_reg(M5PM1_REG_IRQ_MASK2,
                                                 0x3F & ~(M5PM1_IRQ_SYS_5VIN_INSERT |
                                                          M5PM1_IRQ_SYS_5VIN_REMOVE)));
    ESP_ERROR_CHECK_WITHOUT_ABORT(pmic_update_reg(M5PM1_REG_GPIO_FUNC0,
                                                  M5PM1_GPIO_FUNC_MASK(1),
                                                  M5PM1_GPIO_FUNC_IRQ(1)));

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

static esp_err_t read_battery_voltage_median(int *voltage_mv)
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
    return ESP_OK;
}

esp_err_t stick_s3_board_battery_level(int *level_percent)
{
    if (!level_percent) {
        return ESP_ERR_INVALID_ARG;
    }

    int voltage_mv = 0;
    esp_err_t err = read_battery_voltage_median(&voltage_mv);
    if (err != ESP_OK) {
        return err;
    }

    bool charging = false;
    bool usb_powered = false;
    if (stick_s3_board_battery_charging(&charging) != ESP_OK) {
        charging = false;
    }
    if (stick_s3_board_usb_powered(&usb_powered) != ESP_OK) {
        usb_powered = false;
    }
    const bool external_power = charging || usb_powered;
    const int raw_percent = battery_percent_from_voltage(voltage_mv);

    if (!s_battery_initialized) {
        s_battery_percent = raw_percent;
        s_battery_full_latched = external_power && voltage_mv >= BATTERY_FULL_MV;
        if (s_battery_full_latched) {
            s_battery_percent = 100;
        }
        s_battery_external_power = external_power;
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
        if (voltage_mv >= BATTERY_FULL_MV) {
            s_battery_full_latched = true;
        }
        if (s_battery_full_latched) {
            s_battery_percent = 100;
        }
        /* Otherwise hold the last discharge estimate: charging voltage is
         * not a usable state-of-charge signal. */
    } else {
        if (external_power_changed) {
            battery_history_reset(s_battery_percent);
        } else {
            battery_history_push(raw_percent);
        }

        if (s_battery_full_latched) {
            s_battery_percent = 100;
            if (voltage_mv < BATTERY_FULL_RELEASE_MV) {
                s_battery_full_latched = false;
                battery_history_reset(100);
            }
        } else {
            const int filtered_percent = battery_history_median();
            int delta = filtered_percent - s_battery_percent;
            if (delta < 0) {
                delta = -delta;
            }
            if (delta >= BATTERY_LEVEL_HYSTERESIS) {
                s_battery_percent = filtered_percent;
            }
        }
    }

    ESP_LOGD(TAG, "battery %d mV raw=%d -> %d%% charging=%d usb=%d",
             voltage_mv, raw_percent, s_battery_percent, charging, usb_powered);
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

void stick_s3_board_prepare_deep_sleep(void)
{
    if (!s_pmic_dev) {
        return;
    }

    ESP_ERROR_CHECK_WITHOUT_ABORT(pmic_update_reg(M5PM1_REG_GPIO_OUT,
                                                  M5PM1_GPIO2_L3B_POWER_EN, 0));
    ESP_ERROR_CHECK_WITHOUT_ABORT(pmic_update_reg(M5PM1_REG_GPIO_DRV,
                                                  M5PM1_GPIO2_L3B_POWER_EN, 0));
}

bool stick_s3_side_button_pressed(void)
{
    return read_active_low_button(STICK_S3_PIN_BUTTON_SIDE);
}
