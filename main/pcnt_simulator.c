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

    ESP_LOGI(TAG, "Target frequency: %d Hz, Half period: %d μs", params->frequency_hz, half_period_us);

    int pulse_count = 0;
    while (*(params->running)) {
        gpio_set_level(params->gpio_num, 0);
        esp_rom_delay_us(half_period_us);  // Use precise timing always

        gpio_set_level(params->gpio_num, 1);
        esp_rom_delay_us(half_period_us);  // Use precise timing always

        // Yield to other tasks periodically to prevent watchdog timeout
        pulse_count++;
        if (pulse_count >= 50) {  // Every 50 pulses, yield briefly
            vTaskDelay(1);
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