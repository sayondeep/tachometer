/*
 * SPDX-FileCopyrightText: 2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "driver/pulse_cnt.h"
#include "driver/gpio.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Tachometer configuration structure
 */
typedef struct {
    gpio_num_t signal_gpio;          /*!< GPIO pin for square wave input signal */
    int low_limit;                   /*!< Lower count limit (typically negative) */
    int high_limit;                  /*!< Upper count limit (typically positive) */
    uint32_t glitch_filter_ns;       /*!< Glitch filter in nanoseconds (0 to disable) */
    bool count_rising_edge;          /*!< Count rising edges of square wave */
    bool count_falling_edge;         /*!< Count falling edges of square wave */
    uint32_t sample_period_ms;       /*!< Sampling period for RPM calculation in milliseconds */
    uint16_t pulses_per_revolution;  /*!< Number of pulses per full revolution */
    bool enable_interrupts;          /*!< Enable interrupt-based operation */
    int watch_point_value;           /*!< PCNT watch point value for interrupts (0 = auto-calculate) */

    // Distance calculation parameters (optional)
    float gear_ratio;                /*!< Gear reduction ratio (motor_revs / output_revs), 0 = no gears */
    float drum_diameter_mm;          /*!< Output drum/spool diameter in mm, 0 = no distance calc */
} tachometer_config_t;

/**
 * @brief Tachometer handle type
 */
typedef struct tachometer_t* tachometer_handle_t;

/**
 * @brief RPM measurement data
 */
typedef struct {
    float rpm;                       /*!< Revolutions per minute */
    int pulse_count;                 /*!< Raw pulse count */
    uint32_t sample_time_ms;         /*!< Actual sampling time in milliseconds */
    uint64_t timestamp_us;           /*!< Timestamp when measurement was taken */

    // Distance data (calculated if gear_ratio and drum_diameter are configured)
    float motor_revolutions;         /*!< Motor revolutions since last measurement */
    float output_revolutions;        /*!< Output shaft revolutions (after gears) */
    float distance_mm;               /*!< Linear distance traveled in millimeters */
} tachometer_rpm_data_t;

/**
 * @brief Event callback function types
 */
typedef bool (*tachometer_rpm_cb_t)(tachometer_handle_t tach, const tachometer_rpm_data_t *rpm_data, void *user_data);
typedef bool (*tachometer_pulse_cb_t)(tachometer_handle_t tach, int pulse_count, void *user_data);

/**
 * @brief Event callback configuration
 */
typedef struct {
    tachometer_rpm_cb_t on_rpm_update;      /*!< Callback when RPM is updated */
    tachometer_pulse_cb_t on_pulse_received; /*!< Callback when pulses are received (interrupt-based) */
    uint32_t pulse_threshold;                /*!< Number of pulses to trigger pulse callback (0 = every pulse) */
} tachometer_event_callbacks_t;

/**
 * @brief Default tachometer configuration
 */
#define TACHOMETER_DEFAULT_CONFIG() { \
    .signal_gpio = GPIO_NUM_0, \
    .low_limit = -1000, \
    .high_limit = 1000, \
    .glitch_filter_ns = 1000, \
    .count_rising_edge = true, \
    .count_falling_edge = false, \
    .sample_period_ms = 1000, \
    .pulses_per_revolution = 12, \
    .enable_interrupts = true, \
    .watch_point_value = 0, \
    .gear_ratio = 0.0f, \
    .drum_diameter_mm = 0.0f \
}

/**
 * @brief Create a new tachometer instance
 *
 * @param config Tachometer configuration
 * @param ret_tach Returned tachometer handle
 * @return
 *      - ESP_OK: Success
 *      - ESP_ERR_INVALID_ARG: Invalid arguments
 *      - ESP_ERR_NO_MEM: Out of memory
 *      - ESP_ERR_NOT_FOUND: No available PCNT unit
 */
esp_err_t tachometer_new(const tachometer_config_t *config, tachometer_handle_t *ret_tach);

/**
 * @brief Delete a tachometer instance
 *
 * @param tach Tachometer handle to delete
 * @return
 *      - ESP_OK: Success
 *      - ESP_ERR_INVALID_ARG: Invalid arguments
 *      - ESP_ERR_INVALID_STATE: Tachometer is still running
 */
esp_err_t tachometer_del(tachometer_handle_t tach);

/**
 * @brief Start the tachometer
 *
 * @param tach Tachometer handle
 * @return
 *      - ESP_OK: Success
 *      - ESP_ERR_INVALID_ARG: Invalid arguments
 *      - ESP_ERR_INVALID_STATE: Tachometer already started
 */
esp_err_t tachometer_start(tachometer_handle_t tach);

/**
 * @brief Stop the tachometer
 *
 * @param tach Tachometer handle
 * @return
 *      - ESP_OK: Success
 *      - ESP_ERR_INVALID_ARG: Invalid arguments
 *      - ESP_ERR_INVALID_STATE: Tachometer already stopped
 */
esp_err_t tachometer_stop(tachometer_handle_t tach);

/**
 * @brief Get current RPM measurement
 *
 * @param tach Tachometer handle
 * @param rpm_data Pointer to store RPM data
 * @return
 *      - ESP_OK: Success
 *      - ESP_ERR_INVALID_ARG: Invalid arguments
 *      - ESP_ERR_INVALID_STATE: Tachometer not started
 */
esp_err_t tachometer_get_rpm(tachometer_handle_t tach, tachometer_rpm_data_t *rpm_data);

/**
 * @brief Calculate RPM from raw pulse count and time data (safe for main task)
 *
 * @param tach Tachometer handle
 * @param pulse_count Current pulse count
 * @param time_diff_us Time difference in microseconds
 * @return Calculated RPM value
 */
float tachometer_calculate_rpm(tachometer_handle_t tach, int pulse_count_diff, uint64_t time_diff_us);

/**
 * @brief Calculate distance traveled from pulse count (with gear ratio and drum diameter)
 *
 * @param tach Tachometer handle
 * @param pulse_count Total pulse count
 * @param data RPM data structure to fill with distance calculations
 * @return ESP_OK on success
 */
esp_err_t tachometer_calculate_distance(tachometer_handle_t tach, int pulse_count, tachometer_rpm_data_t *data);

/**
 * @brief Get raw pulse count
 *
 * @param tach Tachometer handle
 * @param count Pointer to store pulse count
 * @return
 *      - ESP_OK: Success
 *      - ESP_ERR_INVALID_ARG: Invalid arguments
 */
esp_err_t tachometer_get_pulse_count(tachometer_handle_t tach, int *count);

/**
 * @brief Clear/reset the pulse count
 *
 * @param tach Tachometer handle
 * @return
 *      - ESP_OK: Success
 *      - ESP_ERR_INVALID_ARG: Invalid arguments
 */
esp_err_t tachometer_clear_count(tachometer_handle_t tach);

/**
 * @brief Register event callbacks
 *
 * @param tach Tachometer handle
 * @param cbs Event callbacks configuration
 * @param user_data User data to pass to callbacks
 * @return
 *      - ESP_OK: Success
 *      - ESP_ERR_INVALID_ARG: Invalid arguments
 */
esp_err_t tachometer_register_event_callbacks(tachometer_handle_t tach,
                                             const tachometer_event_callbacks_t *cbs,
                                             void *user_data);

/**
 * @brief Start automatic RPM monitoring with callbacks
 *
 * @param tach Tachometer handle
 * @return
 *      - ESP_OK: Success
 *      - ESP_ERR_INVALID_ARG: Invalid arguments
 *      - ESP_ERR_INVALID_STATE: Already monitoring or callbacks not registered
 */
esp_err_t tachometer_start_monitoring(tachometer_handle_t tach);

/**
 * @brief Stop automatic RPM monitoring
 *
 * @param tach Tachometer handle
 * @return
 *      - ESP_OK: Success
 *      - ESP_ERR_INVALID_ARG: Invalid arguments
 */
esp_err_t tachometer_stop_monitoring(tachometer_handle_t tach);

#ifdef __cplusplus
}
#endif