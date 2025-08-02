/*
 * SPDX-FileCopyrightText: 2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "pcnt_simulator.h"

static const char *TAG = "pcnt_simulator";

esp_err_t pcnt_simulator_init_gpio(gpio_num_t gpio_num)
{
    gpio_config_t io_conf = {
        .intr_type = GPIO_INTR_DISABLE,
        .mode = GPIO_MODE_OUTPUT,
        .pin_bit_mask = (1ULL << gpio_num),
        .pull_down_en = 0,
        .pull_up_en = 0,
    };

    esp_err_t ret = gpio_config(&io_conf);
    if (ret == ESP_OK) {
        gpio_set_level(gpio_num, 0);  // Start with low level
        ESP_LOGI(TAG, "Simulator GPIO %d initialized", gpio_num);
    }

    return ret;
}

void pcnt_simulator_generate_pulses(gpio_num_t gpio_num, int num_pulses, int frequency_hz)
{
    if (frequency_hz <= 0 || num_pulses <= 0) {
        ESP_LOGW(TAG, "Invalid parameters: pulses=%d, freq=%d", num_pulses, frequency_hz);
        return;
    }

    int half_period_us = (1000000 / frequency_hz) / 2;

    ESP_LOGI(TAG, "Generating %d pulses at %d Hz on GPIO %d", num_pulses, frequency_hz, gpio_num);

    for (int i = 0; i < num_pulses; i++) {
        // Rising edge
        gpio_set_level(gpio_num, 0);
        esp_rom_delay_us(half_period_us);
        gpio_set_level(gpio_num, 1);
        esp_rom_delay_us(half_period_us);
    }

    ESP_LOGI(TAG, "Generated %d pulses", num_pulses);
}

void pcnt_simulator_generate_burst(gpio_num_t gpio_num, int burst_count, int pulses_per_burst,
                                  int burst_frequency_hz, int burst_interval_ms)
{
    ESP_LOGI(TAG, "Generating %d bursts of %d pulses each at %d Hz",
             burst_count, pulses_per_burst, burst_frequency_hz);

    for (int burst = 0; burst < burst_count; burst++) {
        ESP_LOGI(TAG, "Burst %d/%d", burst + 1, burst_count);
        pcnt_simulator_generate_pulses(gpio_num, pulses_per_burst, burst_frequency_hz);

        if (burst < burst_count - 1) {  // Don't delay after last burst
            vTaskDelay(pdMS_TO_TICKS(burst_interval_ms));
        }
    }
}

void pcnt_simulator_sweep_frequency(gpio_num_t gpio_num, int start_freq_hz, int end_freq_hz,
                                   int duration_sec, int step_duration_ms)
{
    if (start_freq_hz <= 0 || end_freq_hz <= 0 || duration_sec <= 0) {
        ESP_LOGW(TAG, "Invalid sweep parameters");
        return;
    }

    int total_steps = (duration_sec * 1000) / step_duration_ms;
    float freq_step = (float)(end_freq_hz - start_freq_hz) / total_steps;

    ESP_LOGI(TAG, "Frequency sweep: %d Hz -> %d Hz over %d seconds",
             start_freq_hz, end_freq_hz, duration_sec);

    for (int step = 0; step < total_steps; step++) {
        int current_freq = start_freq_hz + (int)(freq_step * step);
        int pulses_in_step = (current_freq * step_duration_ms) / 1000;

        if (pulses_in_step > 0) {
            pcnt_simulator_generate_pulses(gpio_num, pulses_in_step, current_freq);
        }

        // Brief pause between frequency steps
        vTaskDelay(pdMS_TO_TICKS(10));
    }

    ESP_LOGI(TAG, "Frequency sweep completed");
}

void pcnt_simulator_rpm_simulation(gpio_num_t gpio_num, int rpm, int pulses_per_rev, int duration_sec)
{
    if (rpm <= 0 || pulses_per_rev <= 0 || duration_sec <= 0) {
        ESP_LOGW(TAG, "Invalid RPM simulation parameters");
        return;
    }

    // Calculate frequency: RPM * pulses_per_rev / 60
    float frequency_hz = (float)(rpm * pulses_per_rev) / 60.0f;
    int total_pulses = (int)(frequency_hz * duration_sec);

    ESP_LOGI(TAG, "RPM simulation: %d RPM, %d PPR, %.2f Hz, %d total pulses",
             rpm, pulses_per_rev, frequency_hz, total_pulses);

    pcnt_simulator_generate_pulses(gpio_num, total_pulses, (int)frequency_hz);
}

typedef struct {
    gpio_num_t gpio_num;
    int frequency_hz;
    volatile bool *running;
} continuous_sim_params_t;

static void continuous_simulator_task(void *pvParameters)
{
    continuous_sim_params_t *params = (continuous_sim_params_t *)pvParameters;

    int half_period_us = (1000000 / params->frequency_hz) / 2;

    ESP_LOGI(TAG, "Continuous simulation started at %d Hz", params->frequency_hz);

    // Use FreeRTOS delays for better task scheduling
    int delay_ticks = pdMS_TO_TICKS((half_period_us + 500) / 1000); // Convert to ticks, round up
    if (delay_ticks < 1) delay_ticks = 1; // Minimum 1 tick

    int pulse_count = 0;
    while (*(params->running)) {
        gpio_set_level(params->gpio_num, 0);

        // For high frequencies, use microsecond delay; for low frequencies, use task delay
        if (half_period_us < 10000) { // < 10ms
            esp_rom_delay_us(half_period_us);
        } else {
            vTaskDelay(delay_ticks);
        }

        gpio_set_level(params->gpio_num, 1);

        if (half_period_us < 10000) {
            esp_rom_delay_us(half_period_us);
        } else {
            vTaskDelay(delay_ticks);
        }

        // Reset watchdog periodically (every 100 pulses or every second)
        pulse_count++;
        if (pulse_count >= 100 || (pulse_count % params->frequency_hz) == 0) {
            vTaskDelay(1); // Brief yield to other tasks and reset watchdog
            pulse_count = 0;
        }
    }

    ESP_LOGI(TAG, "Continuous simulation stopped");
    vTaskDelete(NULL);
}

TaskHandle_t pcnt_simulator_start_continuous(gpio_num_t gpio_num, int frequency_hz, volatile bool *running)
{
    static continuous_sim_params_t params;
    params.gpio_num = gpio_num;
    params.frequency_hz = frequency_hz;
    params.running = running;

    TaskHandle_t task_handle;
    BaseType_t result = xTaskCreate(continuous_simulator_task, "pcnt_sim", 2048, &params, 5, &task_handle);

    if (result == pdPASS) {
        ESP_LOGI(TAG, "Continuous simulator task started");
        return task_handle;
    } else {
        ESP_LOGE(TAG, "Failed to create continuous simulator task");
        return NULL;
    }
}