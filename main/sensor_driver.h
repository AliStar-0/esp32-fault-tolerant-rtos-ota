#ifndef SENSOR_DRIVER_H
#define SENSOR_DRIVER_H

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

typedef struct {
    float accel_x_g;
    float accel_y_g;
    float accel_z_g;
    float gyro_x_dps;
    float gyro_y_dps;
    float gyro_z_dps;
    float temp_c;
    uint32_t sequence_num;
    bool hardware_verified;
} imu_sample_t;

/**
 * @brief Initialize I2C master bus and probe MPU6050 WHO_AM_I register.
 *        Falls back gracefully to simulated samples if hardware is not attached.
 *
 * @return true if physical MPU6050 responded over I2C, false if running in simulation mode.
 */
bool sensor_driver_init(void);

/**
 * @brief Read a single 6-axis IMU + temperature frame.
 *
 * @param[out] out_sample Pointer to populated sample struct.
 * @return ESP_OK on valid read, or ESP_ERR_* on I2C bus fault.
 */
esp_err_t sensor_driver_read(imu_sample_t *out_sample);

#endif // SENSOR_DRIVER_H
