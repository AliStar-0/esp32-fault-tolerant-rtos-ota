#include "sensor_driver.h"
#include <math.h>
#include "driver/i2c.h"
#include "esp_log.h"
#include "sdkconfig.h"

static const char *TAG = "SENSOR_DRV";

#define I2C_MASTER_NUM          I2C_NUM_0
#define I2C_MASTER_FREQ_HZ      400000
#define I2C_TIMEOUT_MS          50

/* MPU6050 Register Map */
#define MPU6050_ADDR            0x68
#define MPU6050_REG_PWR_MGMT_1  0x6B
#define MPU6050_REG_ACCEL_XOUT  0x3B
#define MPU6050_REG_WHO_AM_I    0x75

static bool s_hw_detected = false;
static uint32_t s_seq = 0;

static esp_err_t mpu6050_write_byte(uint8_t reg, uint8_t val) {
    uint8_t buf[2] = {reg, val};
    return i2c_master_write_to_device(
        I2C_MASTER_NUM,
        MPU6050_ADDR,
        buf,
        sizeof(buf),
        pdMS_TO_TICKS(I2C_TIMEOUT_MS)
    );
}

static esp_err_t mpu6050_read_bytes(uint8_t reg, uint8_t *data, size_t len) {
    return i2c_master_write_read_device(
        I2C_MASTER_NUM,
        MPU6050_ADDR,
        &reg,
        1,
        data,
        len,
        pdMS_TO_TICKS(I2C_TIMEOUT_MS)
    );
}

bool sensor_driver_init(void) {
    i2c_config_t conf = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = CONFIG_NODE_I2C_SDA_GPIO,
        .scl_io_num = CONFIG_NODE_I2C_SCL_GPIO,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = I2C_MASTER_FREQ_HZ,
    };

    esp_err_t err = i2c_param_config(I2C_MASTER_NUM, &conf);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "I2C param config failed: %s", esp_err_to_name(err));
        return false;
    }

    err = i2c_driver_install(I2C_MASTER_NUM, conf.mode, 0, 0, 0);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "I2C driver install failed: %s", esp_err_to_name(err));
        return false;
    }

    uint8_t who_am_i = 0;
    err = mpu6050_read_bytes(MPU6050_REG_WHO_AM_I, &who_am_i, 1);
    if (err == ESP_OK && (who_am_i == 0x68 || who_am_i == 0x70 || who_am_i == 0x72)) {
        /* Wake up MPU6050 from sleep mode */
        if (mpu6050_write_byte(MPU6050_REG_PWR_MGMT_1, 0x00) == ESP_OK) {
            s_hw_detected = true;
            ESP_LOGI(TAG, "MPU6050 detected (WHO_AM_I=0x%02X) on SDA=%d, SCL=%d",
                     who_am_i, CONFIG_NODE_I2C_SDA_GPIO, CONFIG_NODE_I2C_SCL_GPIO);
            return true;
        }
    }

    s_hw_detected = false;
    ESP_LOGW(TAG, "MPU6050 not detected at 0x68 (err=%s). Running in simulated sensor mode.",
             esp_err_to_name(err));
    return false;
}

esp_err_t sensor_driver_read(imu_sample_t *out_sample) {
    if (!out_sample) {
        return ESP_ERR_INVALID_ARG;
    }

    out_sample->sequence_num = ++s_seq;
    out_sample->hardware_verified = s_hw_detected;

    if (!s_hw_detected) {
        /* Deterministic synthetic waveform for bench testing without physical IMU */
        float phase = (float)s_seq * 0.05f;
        out_sample->accel_x_g = 0.02f * sinf(phase);
        out_sample->accel_y_g = 0.02f * cosf(phase);
        out_sample->accel_z_g = 1.00f;
        out_sample->gyro_x_dps = 0.5f * sinf(phase);
        out_sample->gyro_y_dps = -0.3f * cosf(phase);
        out_sample->gyro_z_dps = 0.1f;
        out_sample->temp_c = 28.5f;
        return ESP_OK;
    }

    uint8_t raw[14] = {0};
    esp_err_t err = mpu6050_read_bytes(MPU6050_REG_ACCEL_XOUT, raw, sizeof(raw));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "I2C burst read failed: %s", esp_err_to_name(err));
        return err;
    }

    int16_t ax = (int16_t)((raw[0] << 8) | raw[1]);
    int16_t ay = (int16_t)((raw[2] << 8) | raw[3]);
    int16_t az = (int16_t)((raw[4] << 8) | raw[5]);
    int16_t temp_raw = (int16_t)((raw[6] << 8) | raw[7]);
    int16_t gx = (int16_t)((raw[8] << 8) | raw[9]);
    int16_t gy = (int16_t)((raw[10] << 8) | raw[11]);
    int16_t gz = (int16_t)((raw[12] << 8) | raw[13]);

    /* Default MPU6050 full-scale ranges: +/-2g (16384 LSB/g) and +/-250 dps (131 LSB/dps) */
    out_sample->accel_x_g = (float)ax / 16384.0f;
    out_sample->accel_y_g = (float)ay / 16384.0f;
    out_sample->accel_z_g = (float)az / 16384.0f;
    out_sample->temp_c    = ((float)temp_raw / 340.0f) + 36.53f;
    out_sample->gyro_x_dps = (float)gx / 131.0f;
    out_sample->gyro_y_dps = (float)gy / 131.0f;
    out_sample->gyro_z_dps = (float)gz / 131.0f;

    return ESP_OK;
}
