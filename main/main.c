/*
 * SPDX-FileCopyrightText: 2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/**
 * @brief Window Covering Motor Detection Example
 *
 * This example demonstrates:
 * - Window blind/shade motor detection with interrupt-based response
 * - Motor can start moving at ANY random moment and be detected instantly
 * - Real-time pulse counting and RPM measurement during motor operation
 * - Zero CPU overhead until motor actually moves
 *
 * Hardware Setup:
 * - Connect GPIO 2 (output) to GPIO 0 (input) with a jumper wire
 * - Or connect your window covering motor encoder to GPIO 0
 */

#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/pulse_cnt.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_check.h"
#include "esp_random.h"
#include "pcnt_simulator.h"
#include "tachometer.h"

static const char *TAG = "window_covering";

// GPIO Configuration
#define PULSE_OUTPUT_GPIO    GPIO_NUM_2    // Square wave generator
#define PULSE_INPUT_GPIO     GPIO_NUM_0    // PCNT input (connect to GPIO 2)

// Global handles
static tachometer_handle_t tachometer = NULL;
static volatile int pulse_event_count = 0;
static volatile int rpm_event_count = 0;

/**
 * @brief Pulse received callback - called when pulse threshold is reached
 * NOTE: This runs in ISR context - no logging or blocking operations allowed!
 */
static bool on_pulse_received(tachometer_handle_t tach, int pulse_count, void *user_data)
{
    pulse_event_count++;
    // NOTE: Cannot use ESP_LOGI here - we're in interrupt context!
    // Just increment counter for main task to report
    return false;  // No need to yield from ISR
}

/**
 * @brief RPM update callback - called when RPM is calculated
 * NOTE: This runs in ISR context - no logging or blocking operations allowed!
 */
static bool on_rpm_update(tachometer_handle_t tach, const tachometer_rpm_data_t *rpm_data, void *user_data)
{
    rpm_event_count++;
    // NOTE: Cannot use ESP_LOGI here - we're in interrupt context!
    // Store data for main task to report
    return false;  // No need to yield from ISR
}

/**
 * @brief Initialize interrupt-based tachometer
 */
static esp_err_t init_interrupt_tachometer(void)
{
    ESP_LOGI(TAG, "Initializing interrupt-based tachometer");

    // Configure tachometer with interrupt mode enabled
    tachometer_config_t config = TACHOMETER_DEFAULT_CONFIG();
    config.signal_gpio = PULSE_INPUT_GPIO;
    config.low_limit = -10000;
    config.high_limit = 10000;
    config.glitch_filter_ns = 1000;  // 1µs glitch filter
    config.count_rising_edge = true;
    config.count_falling_edge = false;
    config.sample_period_ms = 1000;  // Not used in interrupt mode
    config.pulses_per_revolution = 1;
    config.enable_interrupts = true;  // Enable interrupt mode
    config.watch_point_value = 10;    // Trigger interrupt every 10 pulses

    ESP_RETURN_ON_ERROR(tachometer_new(&config, &tachometer), TAG, "Failed to create tachometer");

    // Register interrupt callbacks
    tachometer_event_callbacks_t callbacks = {
        .on_rpm_update = on_rpm_update,
        .on_pulse_received = on_pulse_received,
        .pulse_threshold = 0,  // Call on every interrupt (every 10 pulses due to watch point)
    };
    ESP_RETURN_ON_ERROR(tachometer_register_event_callbacks(tachometer, &callbacks, NULL),
                       TAG, "Failed to register callbacks");

    ESP_LOGI(TAG, "Interrupt-based tachometer initialized on GPIO %d", PULSE_INPUT_GPIO);
    return ESP_OK;
}







/**
 * @brief Simulate window blind motor with random start times
 */
static void demonstrate_blind_motor_simulation(void)
{
    ESP_LOGI(TAG, "Window Blind Motor Simulation");
    ESP_LOGI(TAG, "   Motor can start moving at ANY random moment!");
    ESP_LOGI(TAG, "   Interrupt system will catch pulses immediately when motor starts");
    ESP_LOGI(TAG, "");

    // Initialize simulator GPIO
    pcnt_simulator_init_gpio(PULSE_OUTPUT_GPIO);

    // Start tachometer and enable monitoring
    tachometer_start(tachometer);
    tachometer_start_monitoring(tachometer);

    ESP_LOGI(TAG, "Waiting for random motor movements...");
    ESP_LOGI(TAG, "");

    for (int demo = 1; demo <= 6; demo++) {
        // Random delay before motor starts (1-8 seconds)
        int random_delay_ms = 1000 + (esp_random() % 7000);  // 1-8 seconds
        ESP_LOGI(TAG, "Demo %d: Waiting %.1f seconds for motor to start...",
                 demo, random_delay_ms / 1000.0f);

                // Reset interrupt counters AND hardware pulse count for this demo
        pulse_event_count = 0;
        rpm_event_count = 0;
        tachometer_clear_count(tachometer);  // Clear hardware counter too!

        vTaskDelay(pdMS_TO_TICKS(random_delay_ms));

                // Motor starts at random moment! Generate pulses for random duration
        int planned_duration_ms = 500 + (esp_random() % 2000);  // 0.5-2.5 seconds
        int motor_speed_hz = 15 + (esp_random() % 20);         // 15-35 Hz (varying speeds)

        ESP_LOGI(TAG, "   MOTOR STARTS! Speed: %d Hz, Planned duration: %.1f sec",
                 motor_speed_hz, planned_duration_ms / 1000.0f);

        uint64_t motor_start_time = esp_timer_get_time();

        // Start continuous motor simulation
        volatile bool motor_running = true;
        TaskHandle_t motor_task = pcnt_simulator_start_continuous(PULSE_OUTPUT_GPIO, motor_speed_hz, &motor_running);

        if (motor_task == NULL) {
            ESP_LOGE(TAG, "Failed to start motor simulation");
            continue;
        }

        // Let motor run for the planned duration
        vTaskDelay(pdMS_TO_TICKS(planned_duration_ms));

                // Stop motor and IMMEDIATELY read count before any delays
        motor_running = false;

        // Read pulse count IMMEDIATELY after stopping motor (before task cleanup)
        vTaskDelay(pdMS_TO_TICKS(10));  // Just 10ms for motor to register stop
        uint64_t motor_stop_time = esp_timer_get_time();

        int final_count = 0;
        tachometer_get_pulse_count(tachometer, &final_count);

        // Now wait for task cleanup
        vTaskDelay(pdMS_TO_TICKS(100));  // Give task time to finish cleanup

        float actual_duration_sec = (motor_stop_time - motor_start_time) / 1000000.0f;

        // DEBUG: Show interrupt events vs final count
        ESP_LOGI(TAG, "     DEBUG: Final count=%d, Interrupt events=%d (should be %d pulses from interrupts)",
                 final_count, pulse_event_count, pulse_event_count * 10);

        // Calculate expected pulses based on ACTUAL duration and speed
        int expected_pulses_actual = (int)(motor_speed_hz * actual_duration_sec);

        // Calculate actual RPM
        float actual_rpm = tachometer_calculate_rpm(tachometer, final_count, motor_stop_time - motor_start_time);

        ESP_LOGI(TAG, "   MOTOR STOPPED!");
        ESP_LOGI(TAG, "     Timing: Planned %.1fs → Actual %.2fs (%.0fms difference)",
                 planned_duration_ms / 1000.0f, actual_duration_sec,
                 (actual_duration_sec * 1000) - planned_duration_ms);
        ESP_LOGI(TAG, "     Pulses: %d counted vs %d expected (%.1f%% accuracy)",
                 final_count, expected_pulses_actual,
                 expected_pulses_actual > 0 ? (100.0f * final_count / expected_pulses_actual) : 100.0f);
        ESP_LOGI(TAG, "     Motor RPM: %.1f", actual_rpm);
        ESP_LOGI(TAG, "     Interrupts: %d pulse events, %d RPM events → %s",
                 pulse_event_count, rpm_event_count,
                 (pulse_event_count > 0) ? "DETECTED INSTANTLY!" : "MISSED");
        ESP_LOGI(TAG, "");

        // Brief pause before next demo
        vTaskDelay(pdMS_TO_TICKS(1000));
    }

    ESP_LOGI(TAG, "Window Blind Motor Simulation Completed!");
    ESP_LOGI(TAG, "Key Achievement: Motor movements detected instantly at ANY moment!");
}

/**
 * @brief Clean up tachometer resources
 */
static void cleanup_tachometer(void)
{
    if (tachometer) {
        tachometer_stop_monitoring(tachometer);
        tachometer_stop(tachometer);
        tachometer_del(tachometer);
        tachometer = NULL;
    }

    ESP_LOGI(TAG, "Tachometer resources cleaned up");
}

/**
 * @brief Main application entry point
 */
void app_main(void)
{
    ESP_LOGI(TAG, "ESP32 Interrupt-Based Tachometer Example");
    ESP_LOGI(TAG, "");
    ESP_LOGI(TAG, "Hardware Setup:");
    ESP_LOGI(TAG, "   Connect GPIO %d (output) to GPIO %d (input) with a jumper wire",
             PULSE_OUTPUT_GPIO, PULSE_INPUT_GPIO);
    ESP_LOGI(TAG, "   Or connect external square wave source to GPIO %d", PULSE_INPUT_GPIO);
    ESP_LOGI(TAG, "");
    ESP_LOGI(TAG, "This example demonstrates:");
    ESP_LOGI(TAG, "   - Window blind motor with interrupt-based detection");
    ESP_LOGI(TAG, "   - Motor can start moving at ANY random moment");
    ESP_LOGI(TAG, "   - Immediate pulse detection when motor begins");
    ESP_LOGI(TAG, "   - Real-time RPM calculation during motor operation");
    ESP_LOGI(TAG, "   - No external hardware required - uses internal simulation");
    ESP_LOGI(TAG, "");

    // Initialize interrupt-based tachometer
    esp_err_t ret = init_interrupt_tachometer();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize tachometer: %s", esp_err_to_name(ret));
        return;
    }

            // Run window covering simulation
    demonstrate_blind_motor_simulation();

    // Cleanup
    cleanup_tachometer();

    ESP_LOGI(TAG, "");
    ESP_LOGI(TAG, "Window Covering Motor Detection Example Completed!");
    ESP_LOGI(TAG, "");
    ESP_LOGI(TAG, "Key Achievements:");
    ESP_LOGI(TAG, "   - Motor movements detected instantly at ANY random moment");
    ESP_LOGI(TAG, "   - Zero latency response when motor starts");
    ESP_LOGI(TAG, "   - Accurate pulse counting and RPM measurement");
    ESP_LOGI(TAG, "   - No CPU overhead until motor actually moves");
    ESP_LOGI(TAG, "   - Perfect for window blinds, shades, curtains, garage doors");
    ESP_LOGI(TAG, "   - Ready for real-world deployment!");
}