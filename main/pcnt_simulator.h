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
 * @brief Generate bursts of pulses with intervals
 *
 * @param gpio_num GPIO pin to generate pulses on
 * @param burst_count Number of bursts
 * @param pulses_per_burst Pulses in each burst
 * @param burst_frequency_hz Frequency within each burst
 * @param burst_interval_ms Interval between bursts in milliseconds
 */
void pcnt_simulator_generate_burst(gpio_num_t gpio_num, int burst_count, int pulses_per_burst,
                                  int burst_frequency_hz, int burst_interval_ms);

/**
 * @brief Generate frequency sweep from start to end frequency
 *
 * @param gpio_num GPIO pin to generate pulses on
 * @param start_freq_hz Starting frequency
 * @param end_freq_hz Ending frequency
 * @param duration_sec Total duration of sweep
 * @param step_duration_ms Duration of each frequency step
 */
void pcnt_simulator_sweep_frequency(gpio_num_t gpio_num, int start_freq_hz, int end_freq_hz,
                                   int duration_sec, int step_duration_ms);

/**
 * @brief Simulate RPM with specified pulses per revolution
 *
 * @param gpio_num GPIO pin to generate pulses on
 * @param rpm Target RPM
 * @param pulses_per_rev Pulses per revolution
 * @param duration_sec Duration of simulation
 */
void pcnt_simulator_rpm_simulation(gpio_num_t gpio_num, int rpm, int pulses_per_rev, int duration_sec);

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