/*
 * SPDX-FileCopyrightText: 2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdlib.h>
#include <string.h>
#include <sys/cdefs.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/timers.h"
#include "esp_log.h"
#include "esp_check.h"
#include "esp_timer.h"
#include "tachometer.h"

static const char *TAG = "tachometer";

/**
 * @brief Tachometer instance structure
 */
struct tachometer_t {
    pcnt_unit_handle_t pcnt_unit;           /*!< PCNT unit handle */
    pcnt_channel_handle_t pcnt_channel;     /*!< PCNT channel handle */
    tachometer_config_t config;             /*!< Configuration */
    bool is_started;                        /*!< Is tachometer started */
    bool is_monitoring;                     /*!< Is automatic monitoring active */

    // RPM calculation
    int last_count;                         /*!< Last pulse count for RPM calculation */
    uint64_t last_timestamp_us;             /*!< Last timestamp for RPM calculation */
    tachometer_rpm_data_t last_rpm_data;    /*!< Last RPM measurement */

    // Event callbacks
    tachometer_event_callbacks_t callbacks; /*!< Event callbacks */
    void *user_data;                        /*!< User data for callbacks */

    // Timer for automatic monitoring
    esp_timer_handle_t monitor_timer;       /*!< Timer for periodic RPM monitoring */
};

static void tachometer_monitor_timer_cb(void *arg);

esp_err_t tachometer_new(const tachometer_config_t *config, tachometer_handle_t *ret_tach)
{
    ESP_RETURN_ON_FALSE(config && ret_tach, ESP_ERR_INVALID_ARG, TAG, "invalid argument");
    ESP_RETURN_ON_FALSE(GPIO_IS_VALID_GPIO(config->signal_gpio), ESP_ERR_INVALID_ARG, TAG, "invalid GPIO");
    ESP_RETURN_ON_FALSE(config->sample_period_ms > 0, ESP_ERR_INVALID_ARG, TAG, "invalid sample period");
    ESP_RETURN_ON_FALSE(config->pulses_per_revolution > 0, ESP_ERR_INVALID_ARG, TAG, "invalid pulses per revolution");

    esp_err_t ret = ESP_OK;
    tachometer_handle_t tach = calloc(1, sizeof(struct tachometer_t));
    ESP_RETURN_ON_FALSE(tach, ESP_ERR_NO_MEM, TAG, "no memory for tachometer");

    // Copy configuration
    memcpy(&tach->config, config, sizeof(tachometer_config_t));

    // Create PCNT unit
    pcnt_unit_config_t unit_config = {
        .low_limit = config->low_limit,
        .high_limit = config->high_limit,
        .intr_priority = 0,
    };
    ESP_GOTO_ON_ERROR(pcnt_new_unit(&unit_config, &tach->pcnt_unit), err, TAG, "create PCNT unit failed");

    // Set glitch filter if specified
    if (config->glitch_filter_ns > 0) {
        pcnt_glitch_filter_config_t filter_config = {
            .max_glitch_ns = config->glitch_filter_ns,
        };
        ESP_GOTO_ON_ERROR(pcnt_unit_set_glitch_filter(tach->pcnt_unit, &filter_config), err, TAG, "set glitch filter failed");
    }

    // Create PCNT channel
    pcnt_chan_config_t chan_config = {
        .edge_gpio_num = config->signal_gpio,
        .level_gpio_num = -1,  // No level signal needed for square wave counting
    };
    ESP_GOTO_ON_ERROR(pcnt_new_channel(tach->pcnt_unit, &chan_config, &tach->pcnt_channel), err, TAG, "create PCNT channel failed");

    // Configure edge detection
    pcnt_channel_edge_action_t rising_action = config->count_rising_edge ? PCNT_CHANNEL_EDGE_ACTION_INCREASE : PCNT_CHANNEL_EDGE_ACTION_HOLD;
    pcnt_channel_edge_action_t falling_action = config->count_falling_edge ? PCNT_CHANNEL_EDGE_ACTION_INCREASE : PCNT_CHANNEL_EDGE_ACTION_HOLD;

    ESP_GOTO_ON_ERROR(pcnt_channel_set_edge_action(tach->pcnt_channel, rising_action, falling_action), err, TAG, "set edge action failed");
    ESP_GOTO_ON_ERROR(pcnt_channel_set_level_action(tach->pcnt_channel, PCNT_CHANNEL_LEVEL_ACTION_KEEP, PCNT_CHANNEL_LEVEL_ACTION_KEEP), err, TAG, "set level action failed");

    // Enable PCNT unit
    ESP_GOTO_ON_ERROR(pcnt_unit_enable(tach->pcnt_unit), err, TAG, "enable PCNT unit failed");

    // Create timer for automatic monitoring
    esp_timer_create_args_t timer_args = {
        .callback = tachometer_monitor_timer_cb,
        .arg = tach,
        .name = "tachometer_monitor",
    };
    ESP_GOTO_ON_ERROR(esp_timer_create(&timer_args, &tach->monitor_timer), err, TAG, "create timer failed");

    *ret_tach = tach;
    ESP_LOGI(TAG, "tachometer created, GPIO: %d, sample period: %ld ms", config->signal_gpio, config->sample_period_ms);
    return ESP_OK;

err:
    if (tach->monitor_timer) {
        esp_timer_delete(tach->monitor_timer);
    }
    if (tach->pcnt_channel) {
        pcnt_del_channel(tach->pcnt_channel);
    }
    if (tach->pcnt_unit) {
        pcnt_unit_disable(tach->pcnt_unit);
        pcnt_del_unit(tach->pcnt_unit);
    }
    free(tach);
    return ret;
}

esp_err_t tachometer_del(tachometer_handle_t tach)
{
    ESP_RETURN_ON_FALSE(tach, ESP_ERR_INVALID_ARG, TAG, "invalid argument");
    ESP_RETURN_ON_FALSE(!tach->is_started, ESP_ERR_INVALID_STATE, TAG, "tachometer is still running");

    // Stop monitoring if active
    if (tach->is_monitoring) {
        tachometer_stop_monitoring(tach);
    }

    // Delete timer
    if (tach->monitor_timer) {
        esp_timer_delete(tach->monitor_timer);
    }

    // Delete PCNT resources
    if (tach->pcnt_channel) {
        pcnt_del_channel(tach->pcnt_channel);
    }
    if (tach->pcnt_unit) {
        pcnt_unit_disable(tach->pcnt_unit);
        pcnt_del_unit(tach->pcnt_unit);
    }

    free(tach);
    ESP_LOGI(TAG, "tachometer deleted");
    return ESP_OK;
}

esp_err_t tachometer_start(tachometer_handle_t tach)
{
    ESP_RETURN_ON_FALSE(tach, ESP_ERR_INVALID_ARG, TAG, "invalid argument");
    ESP_RETURN_ON_FALSE(!tach->is_started, ESP_ERR_INVALID_STATE, TAG, "tachometer already started");

    ESP_RETURN_ON_ERROR(pcnt_unit_clear_count(tach->pcnt_unit), TAG, "clear count failed");
    ESP_RETURN_ON_ERROR(pcnt_unit_start(tach->pcnt_unit), TAG, "start PCNT unit failed");

    tach->is_started = true;
    tach->last_count = 0;
    tach->last_timestamp_us = esp_timer_get_time();

    ESP_LOGI(TAG, "tachometer started");
    return ESP_OK;
}

esp_err_t tachometer_stop(tachometer_handle_t tach)
{
    ESP_RETURN_ON_FALSE(tach, ESP_ERR_INVALID_ARG, TAG, "invalid argument");
    ESP_RETURN_ON_FALSE(tach->is_started, ESP_ERR_INVALID_STATE, TAG, "tachometer not started");

    // Stop monitoring if active
    if (tach->is_monitoring) {
        tachometer_stop_monitoring(tach);
    }

    ESP_RETURN_ON_ERROR(pcnt_unit_stop(tach->pcnt_unit), TAG, "stop PCNT unit failed");
    tach->is_started = false;

    ESP_LOGI(TAG, "tachometer stopped");
    return ESP_OK;
}

esp_err_t tachometer_get_rpm(tachometer_handle_t tach, tachometer_rpm_data_t *rpm_data)
{
    ESP_RETURN_ON_FALSE(tach && rpm_data, ESP_ERR_INVALID_ARG, TAG, "invalid argument");
    ESP_RETURN_ON_FALSE(tach->is_started, ESP_ERR_INVALID_STATE, TAG, "tachometer not started");

    int current_count;
    ESP_RETURN_ON_ERROR(pcnt_unit_get_count(tach->pcnt_unit, &current_count), TAG, "get count failed");

    uint64_t current_timestamp_us = esp_timer_get_time();
    uint64_t time_diff_us = current_timestamp_us - tach->last_timestamp_us;
    int count_diff = current_count - tach->last_count;

    // Calculate RPM: (pulses/time) * (60 seconds) / (pulses_per_revolution)
    float rpm = 0.0f;
    if (time_diff_us > 0) {
        float pulses_per_second = (float)count_diff * 1000000.0f / (float)time_diff_us;
        rpm = (pulses_per_second * 60.0f) / (float)tach->config.pulses_per_revolution;
    }

    // Fill RPM data
    rpm_data->rpm = rpm;
    rpm_data->pulse_count = current_count;
    rpm_data->sample_time_ms = time_diff_us / 1000;
    rpm_data->timestamp_us = current_timestamp_us;

    // Update last values for next calculation
    tach->last_count = current_count;
    tach->last_timestamp_us = current_timestamp_us;
    memcpy(&tach->last_rpm_data, rpm_data, sizeof(tachometer_rpm_data_t));

    return ESP_OK;
}

esp_err_t tachometer_get_pulse_count(tachometer_handle_t tach, int *count)
{
    ESP_RETURN_ON_FALSE(tach && count, ESP_ERR_INVALID_ARG, TAG, "invalid argument");
    return pcnt_unit_get_count(tach->pcnt_unit, count);
}

esp_err_t tachometer_clear_count(tachometer_handle_t tach)
{
    ESP_RETURN_ON_FALSE(tach, ESP_ERR_INVALID_ARG, TAG, "invalid argument");

    esp_err_t ret = pcnt_unit_clear_count(tach->pcnt_unit);
    if (ret == ESP_OK) {
        tach->last_count = 0;
        tach->last_timestamp_us = esp_timer_get_time();
    }
    return ret;
}

esp_err_t tachometer_register_event_callbacks(tachometer_handle_t tach,
                                             const tachometer_event_callbacks_t *cbs,
                                             void *user_data)
{
    ESP_RETURN_ON_FALSE(tach && cbs, ESP_ERR_INVALID_ARG, TAG, "invalid argument");

    memcpy(&tach->callbacks, cbs, sizeof(tachometer_event_callbacks_t));
    tach->user_data = user_data;

    return ESP_OK;
}

static void tachometer_monitor_timer_cb(void *arg)
{
    tachometer_handle_t tach = (tachometer_handle_t)arg;

    if (!tach->is_started || !tach->callbacks.on_rpm_update) {
        return;
    }

    tachometer_rpm_data_t rpm_data;
    if (tachometer_get_rpm(tach, &rpm_data) == ESP_OK) {
        tach->callbacks.on_rpm_update(tach, &rpm_data, tach->user_data);
    }
}

esp_err_t tachometer_start_monitoring(tachometer_handle_t tach)
{
    ESP_RETURN_ON_FALSE(tach, ESP_ERR_INVALID_ARG, TAG, "invalid argument");
    ESP_RETURN_ON_FALSE(!tach->is_monitoring, ESP_ERR_INVALID_STATE, TAG, "already monitoring");
    ESP_RETURN_ON_FALSE(tach->callbacks.on_rpm_update, ESP_ERR_INVALID_STATE, TAG, "callback not registered");

    uint64_t period_us = (uint64_t)tach->config.sample_period_ms * 1000;
    ESP_RETURN_ON_ERROR(esp_timer_start_periodic(tach->monitor_timer, period_us), TAG, "start timer failed");

    tach->is_monitoring = true;
    ESP_LOGI(TAG, "monitoring started, period: %ld ms", tach->config.sample_period_ms);
    return ESP_OK;
}

esp_err_t tachometer_stop_monitoring(tachometer_handle_t tach)
{
    ESP_RETURN_ON_FALSE(tach, ESP_ERR_INVALID_ARG, TAG, "invalid argument");

    if (tach->is_monitoring) {
        ESP_RETURN_ON_ERROR(esp_timer_stop(tach->monitor_timer), TAG, "stop timer failed");
        tach->is_monitoring = false;
        ESP_LOGI(TAG, "monitoring stopped");
    }

    return ESP_OK;
}