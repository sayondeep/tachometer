/*
 * SPDX-FileCopyrightText: 2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdio.h>
#include <inttypes.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "tachometer.h"

static const char *TAG = "tachometer_example";

// GPIO configuration - adjust for your hardware
#define SQUARE_WAVE_INPUT_GPIO    GPIO_NUM_0    // Connect your square wave signal here
#define SQUARE_WAVE_SIMULATE_GPIO GPIO_NUM_2    // For simulation/testing

// Tachometer configuration
#define PULSES_PER_REVOLUTION     1             // 1 pulse per revolution (simple case)
#define RPM_SAMPLE_PERIOD_MS      1000          // Update RPM every 1 second

/**
 * @brief RPM update callback - called automatically when monitoring is enabled
 */
static bool rpm_update_callback(tachometer_handle_t tach, const tachometer_rpm_data_t *rpm_data, void *user_data)
{
    ESP_LOGI(TAG, "🔄 RPM Update - RPM: %.2f, Pulses: %d, Sample time: %ld ms",
             rpm_data->rpm, rpm_data->pulse_count, rpm_data->sample_time_ms);

    // You can add your logic here, like:
    // - Send RPM data to a display
    // - Store data in memory/flash
    // - Trigger alerts for high/low RPM
    // - Control other systems based on RPM

    return false; // Return true if you want to yield from ISR context
}

/**
 * @brief Task to simulate square wave signals for testing
 */
static void square_wave_simulator_task(void *arg)
{
    // Configure GPIO for output to simulate square wave
    gpio_config_t config = {
        .mode = GPIO_MODE_OUTPUT,
        .pin_bit_mask = 1ULL << SQUARE_WAVE_SIMULATE_GPIO,
    };
    gpio_config(&config);

    ESP_LOGI(TAG, "🎯 Starting square wave simulation on GPIO %d", SQUARE_WAVE_SIMULATE_GPIO);

    int pulse_delay_ms = 100; // Start with 10 Hz (100ms period -> ~600 RPM)
    int direction = -1;       // -1 to speed up, +1 to slow down

    while (1) {
        // Generate one pulse (rising edge)
        gpio_set_level(SQUARE_WAVE_SIMULATE_GPIO, 0);
        vTaskDelay(pdMS_TO_TICKS(pulse_delay_ms / 2));
        gpio_set_level(SQUARE_WAVE_SIMULATE_GPIO, 1);
        vTaskDelay(pdMS_TO_TICKS(pulse_delay_ms / 2));

        // Vary the frequency to simulate changing RPM
        pulse_delay_ms += direction * 2;
        if (pulse_delay_ms <= 20) {   // Max speed: ~3000 RPM
            direction = 1;
        } else if (pulse_delay_ms >= 200) { // Min speed: ~300 RPM
            direction = -1;
        }
    }
}

/**
 * @brief Basic tachometer usage example
 */
void basic_tachometer_example(void)
{
    ESP_LOGI(TAG, "🚀 Basic Tachometer Example");

    // Create tachometer configuration
    tachometer_config_t config = TACHOMETER_DEFAULT_CONFIG();
    config.signal_gpio = SQUARE_WAVE_INPUT_GPIO;
    config.count_rising_edge = true;
    config.count_falling_edge = false;
    config.sample_period_ms = RPM_SAMPLE_PERIOD_MS;
    config.pulses_per_revolution = PULSES_PER_REVOLUTION;
    config.glitch_filter_ns = 1000; // 1µs glitch filter

    // Create tachometer instance
    tachometer_handle_t tach;
    ESP_ERROR_CHECK(tachometer_new(&config, &tach));

    // Start the tachometer
    ESP_ERROR_CHECK(tachometer_start(tach));
    ESP_LOGI(TAG, "✅ Tachometer started, monitoring GPIO %d", config.signal_gpio);

    // Manual RPM readings for 10 seconds
    for (int i = 0; i < 10; i++) {
        vTaskDelay(pdMS_TO_TICKS(1000));

        tachometer_rpm_data_t rpm_data;
        if (tachometer_get_rpm(tach, &rpm_data) == ESP_OK) {
            ESP_LOGI(TAG, "📊 Manual Reading %d - RPM: %.2f, Total pulses: %d",
                     i + 1, rpm_data.rpm, rpm_data.pulse_count);
        }
    }

    // Clean up
    ESP_ERROR_CHECK(tachometer_stop(tach));
    ESP_ERROR_CHECK(tachometer_del(tach));
    ESP_LOGI(TAG, "🏁 Basic example completed");
}

/**
 * @brief Advanced tachometer example with automatic monitoring
 */
void advanced_tachometer_example(void)
{
    ESP_LOGI(TAG, "🚀 Advanced Tachometer Example with Auto-Monitoring");

    // Create tachometer with different configuration
    tachometer_config_t config = {
        .signal_gpio = SQUARE_WAVE_INPUT_GPIO,
        .low_limit = -10000,
        .high_limit = 10000,
        .glitch_filter_ns = 1000,
        .count_rising_edge = true,
        .count_falling_edge = false,
        .sample_period_ms = 500,  // Update every 500ms for faster updates
        .pulses_per_revolution = 4  // 4 pulses per revolution (common for encoders)
    };

    tachometer_handle_t tach;
    ESP_ERROR_CHECK(tachometer_new(&config, &tach));

    // Register event callbacks for automatic RPM updates
    tachometer_event_callbacks_t callbacks = {
        .on_rpm_update = rpm_update_callback
    };
    ESP_ERROR_CHECK(tachometer_register_event_callbacks(tach, &callbacks, NULL));

    // Start tachometer and automatic monitoring
    ESP_ERROR_CHECK(tachometer_start(tach));
    ESP_ERROR_CHECK(tachometer_start_monitoring(tach));
    ESP_LOGI(TAG, "✅ Auto-monitoring started (updates every 500ms)");

    // Let it run for 15 seconds with automatic callbacks
    vTaskDelay(pdMS_TO_TICKS(15000));

    // Get some manual readings while monitoring is still active
    ESP_LOGI(TAG, "📋 Getting manual readings while auto-monitoring is active:");
    for (int i = 0; i < 3; i++) {
        int pulse_count;
        if (tachometer_get_pulse_count(tach, &pulse_count) == ESP_OK) {
            ESP_LOGI(TAG, "💡 Raw pulse count: %d", pulse_count);
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }

    // Stop monitoring and clean up
    ESP_ERROR_CHECK(tachometer_stop_monitoring(tach));
    ESP_ERROR_CHECK(tachometer_stop(tach));
    ESP_ERROR_CHECK(tachometer_del(tach));
    ESP_LOGI(TAG, "🏁 Advanced example completed");
}

/**
 * @brief High-frequency motor RPM example
 */
void motor_rpm_example(void)
{
    ESP_LOGI(TAG, "🚀 Motor RPM Monitoring Example");

    // Configuration for a motor with encoder (common setup)
    tachometer_config_t config = {
        .signal_gpio = SQUARE_WAVE_INPUT_GPIO,
        .low_limit = -50000,  // Higher limits for fast motors
        .high_limit = 50000,
        .glitch_filter_ns = 500,  // Shorter filter for high-frequency signals
        .count_rising_edge = true,
        .count_falling_edge = true,  // Count both edges for higher resolution
        .sample_period_ms = 200,     // Fast updates for motor control
        .pulses_per_revolution = 48  // Common encoder resolution
    };

    tachometer_handle_t tach;
    ESP_ERROR_CHECK(tachometer_new(&config, &tach));

    ESP_ERROR_CHECK(tachometer_start(tach));
    ESP_LOGI(TAG, "✅ Motor RPM monitoring started (both edges, 48 PPR)");

    // Monitor for 10 seconds with high-resolution readings
    for (int i = 0; i < 50; i++) {  // 50 readings over 10 seconds
        vTaskDelay(pdMS_TO_TICKS(200));

        tachometer_rpm_data_t rpm_data;
        if (tachometer_get_rpm(tach, &rpm_data) == ESP_OK) {
            if (i % 5 == 0) {  // Log every 5th reading to avoid spam
                ESP_LOGI(TAG, "⚡ Motor RPM: %.1f, Pulse rate: %.1f Hz",
                         rpm_data.rpm,
                         (float)rpm_data.pulse_count * 1000.0f / rpm_data.sample_time_ms);
            }
        }
    }

    ESP_ERROR_CHECK(tachometer_stop(tach));
    ESP_ERROR_CHECK(tachometer_del(tach));
    ESP_LOGI(TAG, "🏁 Motor RPM example completed");
}

/**
 * @brief Main example function - demonstrates various tachometer use cases
 */
void tachometer_example_main(void)
{
    ESP_LOGI(TAG, "🎯 ESP32 Tachometer Examples Starting");
    ESP_LOGI(TAG, "📌 Connect your square wave signal to GPIO %d", SQUARE_WAVE_INPUT_GPIO);
    ESP_LOGI(TAG, "🔧 Or connect GPIO %d to GPIO %d for simulation",
             SQUARE_WAVE_SIMULATE_GPIO, SQUARE_WAVE_INPUT_GPIO);

    // Start the square wave simulator for testing
    xTaskCreate(square_wave_simulator_task, "square_wave_sim", 2048, NULL, 5, NULL);

    // Wait a bit for simulator to start
    vTaskDelay(pdMS_TO_TICKS(2000));

    // Run examples
    basic_tachometer_example();
    vTaskDelay(pdMS_TO_TICKS(2000));

    advanced_tachometer_example();
    vTaskDelay(pdMS_TO_TICKS(2000));

    motor_rpm_example();

    ESP_LOGI(TAG, "✨ All tachometer examples completed!");
    ESP_LOGI(TAG, "💡 Tips:");
    ESP_LOGI(TAG, "   - Adjust pulses_per_revolution for your specific setup");
    ESP_LOGI(TAG, "   - Use glitch filter to eliminate noise");
    ESP_LOGI(TAG, "   - Count both edges for higher resolution");
    ESP_LOGI(TAG, "   - Use callbacks for real-time RPM monitoring");
}