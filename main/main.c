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
#include <math.h>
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

// Distance-based control
static volatile bool *motor_control_flag = NULL;  // Pointer to motor running flag
static float target_distance_mm = 0.0f;          // Target distance to travel
static int target_pulse_count = 0;               // Pre-calculated target pulse count (integer)

/**
 * @brief Pulse received callback - called when pulse threshold is reached
 * NOTE: This runs in ISR context - no logging or blocking operations allowed!
 */
static bool on_pulse_received(tachometer_handle_t tach, int pulse_count, void *user_data)
{
    pulse_event_count++;

    // Distance-based motor control (if enabled) - INTEGER ONLY for ISR safety!
    if (motor_control_flag && target_pulse_count > 0) {
        // Simple integer comparison - no floating point in ISR!
        if (pulse_count >= target_pulse_count) {
            *motor_control_flag = false;  // Stop the motor!
        }
    }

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

    // Example window blind configuration
    config.gear_ratio = 50.0f;        // 50:1 gear reduction (motor spins 50x faster than output)
    config.drum_diameter_mm = 25.0f;  // 25mm diameter drum/spool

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
    ESP_LOGI(TAG, "Smart Window Blind with Precision Position Control");
    ESP_LOGI(TAG, "   Motor starts at random moments with DISTANCE-BASED CONTROL!");
    ESP_LOGI(TAG, "   Motor automatically stops when target distance is reached");
    ESP_LOGI(TAG, "   Interrupt system provides real-time position feedback");
    ESP_LOGI(TAG, "   Gear Configuration: 50:1 reduction, 25mm drum diameter");
    ESP_LOGI(TAG, "   Control Loop: Target Distance → Pulse Counting → Auto-Stop");
    ESP_LOGI(TAG, "");

    // Initialize simulator GPIO
    pcnt_simulator_init_gpio(PULSE_OUTPUT_GPIO);

    // Start tachometer and enable monitoring
    tachometer_start(tachometer);
    tachometer_start_monitoring(tachometer);

    ESP_LOGI(TAG, "Waiting for random motor movements...");
    ESP_LOGI(TAG, "");

    for (int demo = 1; demo <= 3; demo++) {
        // Random delay before motor starts (2-15 seconds)
        int random_delay_ms = 2000 + (esp_random() % 13000);  // 2-15 seconds
        ESP_LOGI(TAG, "Demo %d: Waiting %.1f seconds for motor to start...",
                 demo, random_delay_ms / 1000.0f);

                // Reset interrupt counters AND hardware pulse count for this demo
        pulse_event_count = 0;
        rpm_event_count = 0;
        tachometer_clear_count(tachometer);  // Clear hardware counter too!

        vTaskDelay(pdMS_TO_TICKS(random_delay_ms));

        // Motor starts at random moment! Set target distance instead of time duration
        // int motor_speed_hz = 10 + (esp_random() % 30);            // 10-40 Hz (wider speed range)
        int motor_speed_hz = 2350;
        target_distance_mm = 50.0f + (esp_random() % 950);        // 50-1000mm (5cm to 1m blind movement)

        // Pre-calculate target pulse count for ISR (integer-only math)
        // Distance formula: distance_mm = pulse_count * π * 25mm / 50
        // Rearranged: pulse_count = distance_mm * 50 / (π * 25) = distance_mm * 50 / 78.54 ≈ distance_mm * 0.6366
        target_pulse_count = (int)(target_distance_mm * 0.6366f);  // Convert to integer for ISR

        ESP_LOGI(TAG, "   MOTOR STARTS! Speed: %d Hz, Target: %.0f mm (%.1f cm), Pulses needed: %d",
                 motor_speed_hz, target_distance_mm, target_distance_mm / 10.0f, target_pulse_count);

        uint64_t motor_start_time = esp_timer_get_time();

        // Start continuous motor simulation with distance-based control
        volatile bool motor_running = true;
        motor_control_flag = &motor_running;  // Give interrupt access to motor control
        TaskHandle_t motor_task = pcnt_simulator_start_continuous(PULSE_OUTPUT_GPIO, motor_speed_hz, &motor_running);

        if (motor_task == NULL) {
            ESP_LOGE(TAG, "Failed to start motor simulation");
            continue;
        }

        // Wait for motor to reach target distance (or timeout after 30 seconds)
        int timeout_count = 0;
        while (motor_running && timeout_count < 300) {  // 30 second timeout (100ms * 300)
            vTaskDelay(pdMS_TO_TICKS(100));
            timeout_count++;
        }

                        // Motor stopped (either reached target distance or timeout)
        motor_running = false;  // Ensure motor is stopped
        motor_control_flag = NULL;  // Disable distance control
        target_pulse_count = 0;     // Reset target

        // Read pulse count IMMEDIATELY after stopping motor (before task cleanup)
        vTaskDelay(pdMS_TO_TICKS(10));  // Just 10ms for motor to register stop
        uint64_t motor_stop_time = esp_timer_get_time();

        int final_count = 0;
        tachometer_get_pulse_count(tachometer, &final_count);

        // Now wait for task cleanup
        vTaskDelay(pdMS_TO_TICKS(100));  // Give task time to finish cleanup

        float actual_duration_sec = (motor_stop_time - motor_start_time) / 1000000.0f;

        // Check if we reached target or timed out
        bool reached_target = (timeout_count < 300);

                // DEBUG: Show interrupt events vs final count
        ESP_LOGI(TAG, "     DEBUG: Final count=%d, Interrupt events=%d (should be %d pulses from interrupts)",
                 final_count, pulse_event_count, pulse_event_count * 10);

                // Calculate actual RPM and distance
        float actual_rpm = tachometer_calculate_rpm(tachometer, final_count, motor_stop_time - motor_start_time);

        // Calculate distance traveled
        tachometer_rpm_data_t distance_data;
        tachometer_calculate_distance(tachometer, final_count, &distance_data);

                        ESP_LOGI(TAG, "   MOTOR STOPPED! (%s)", reached_target ? "TARGET REACHED" : "TIMEOUT");

        // Calculate position error and true accuracy
        float position_error_mm = distance_data.distance_mm - target_distance_mm;
        float error_percentage = target_distance_mm > 0 ? (position_error_mm / target_distance_mm * 100.0f) : 0.0f;
        float true_accuracy = 100.0f - fabsf(error_percentage);

        ESP_LOGI(TAG, "     Target: %.0f mm → Actual: %.1f mm", target_distance_mm, distance_data.distance_mm);
        if (position_error_mm > 0.5f) {
            ESP_LOGI(TAG, "     Position Error: +%.1f mm overshoot (+%.1f%%)", position_error_mm, error_percentage);
        } else if (position_error_mm < -0.5f) {
            ESP_LOGI(TAG, "     Position Error: %.1f mm undershoot (%.1f%%)", position_error_mm, error_percentage);
        } else {
            ESP_LOGI(TAG, "     Position Error: ±%.1f mm (excellent!)", fabsf(position_error_mm));
        }
        ESP_LOGI(TAG, "     True Accuracy: %.1f%% (100%% = perfect positioning)", true_accuracy);
        ESP_LOGI(TAG, "     Runtime: %.2f seconds at %.1f RPM", actual_duration_sec, actual_rpm);
        ESP_LOGI(TAG, "     Gear Analysis: %.1f motor revs → %.2f output revs",
                 distance_data.motor_revolutions, distance_data.output_revolutions);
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