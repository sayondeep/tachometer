/*
 * SPDX-FileCopyrightText: 2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize GPIO pin for pulse simulation
 *
 * @param gpio_num GPIO pin number to use for simulation
 * @return esp_err_t ESP_OK on success
 */
esp_err_t pcnt_simulator_init_gpio(gpio_num_t gpio_num);

/**
 * @brief Generate a specific number of pulses at given frequency
 *
 * @param gpio_num GPIO pin to generate pulses on
 * @param num_pulses Number of pulses to generate
 * @param frequency_hz Frequency in Hz
 */
void pcnt_simulator_generate_pulses(gpio_num_t gpio_num, int num_pulses, int frequency_hz);







/**
 * @brief Start continuous pulse generation in a separate task
 *
 * @param gpio_num GPIO pin to generate pulses on
 * @param frequency_hz Frequency for continuous generation
 * @param running Pointer to bool that controls task execution
 * @return TaskHandle_t Handle to the created task, NULL if failed
 */
TaskHandle_t pcnt_simulator_start_continuous(gpio_num_t gpio_num, int frequency_hz, volatile bool *running);

#ifdef __cplusplus
}
#endif