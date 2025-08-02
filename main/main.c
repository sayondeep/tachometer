/*
 * SPDX-FileCopyrightText: 2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/**
 * @brief Interrupt-Based Tachometer Example
 *
 * This example demonstrates:
 * - Interrupt-based pulse counting with immediate response
 * - Real-time RPM calculation triggered by pulse events
 * - Square wave signal generation for testing (no external hardware needed)
 * - Configurable pulse thresholds for callback triggering
 *
 * Hardware Setup:
 * - Connect GPIO 2 (output) to GPIO 0 (input) with a jumper wire
 * - Or connect your external square wave source to GPIO 0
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

static const char *TAG = "interrupt_tachometer";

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
 * @brief Demonstrate interrupt-based pulse counting
 */
static void demonstrate_interrupt_counting(void)
{
    ESP_LOGI(TAG, "Starting Interrupt-Based Counting Demonstration");
    ESP_LOGI(TAG, "   Interrupts will trigger every 10 pulses");
    ESP_LOGI(TAG, "");

    // Initialize simulator GPIO
    pcnt_simulator_init_gpio(PULSE_OUTPUT_GPIO);

    // Start tachometer and enable monitoring
    tachometer_start(tachometer);
    tachometer_start_monitoring(tachometer);

    struct {
        int pulses;
        int frequency_hz;
        int expected_interrupts;
        const char* description;
    } test_cases[] = {
        {25, 10, 2, "Low frequency - 25 pulses at 10 Hz (2 interrupts expected)"},
        {50, 20, 5, "Medium frequency - 50 pulses at 20 Hz (5 interrupts expected)"},
        {100, 30, 10, "High frequency - 100 pulses at 30 Hz (10 interrupts expected)"},
        {200, 50, 20, "Very high frequency - 200 pulses at 50 Hz (20 interrupts expected)"}
    };

    int num_tests = sizeof(test_cases) / sizeof(test_cases[0]);

    for (int i = 0; i < num_tests; i++) {
        ESP_LOGI(TAG, "Test %d: %s", i + 1, test_cases[i].description);

        // Reset counters
        pulse_event_count = 0;
        rpm_event_count = 0;
        tachometer_clear_count(tachometer);

                // Generate test pulses
        ESP_LOGI(TAG, "   Generating %d pulses at %d Hz...", test_cases[i].pulses, test_cases[i].frequency_hz);
        uint64_t start_time = esp_timer_get_time();

        int start_pulse_events = pulse_event_count;
        int start_rpm_events = rpm_event_count;

        pcnt_simulator_generate_pulses(PULSE_OUTPUT_GPIO, test_cases[i].pulses, test_cases[i].frequency_hz);

        // Small delay to ensure all pulses are processed
        vTaskDelay(pdMS_TO_TICKS(200));

        // Check interrupt activity
        int pulse_interrupts_fired = pulse_event_count - start_pulse_events;
        int rpm_interrupts_fired = rpm_event_count - start_rpm_events;
                ESP_LOGI(TAG, "   Interrupts fired during generation: Pulse=%d, RPM=%d",
                 pulse_interrupts_fired, rpm_interrupts_fired);

        uint64_t end_time = esp_timer_get_time();
        float time_sec = (end_time - start_time) / 1000000.0f;

        // Get final count
        int final_count = 0;
        tachometer_get_pulse_count(tachometer, &final_count);

        // Calculate RPM in main task (safe for floating point)
        float calculated_rpm = 0.0f;
        if (time_sec > 0) {
            int count_diff = final_count;
            uint64_t time_diff_us = (uint64_t)(time_sec * 1000000);
            calculated_rpm = tachometer_calculate_rpm(tachometer, count_diff, time_diff_us);
        }

        // Display results
        ESP_LOGI(TAG, "   Results:");
        ESP_LOGI(TAG, "      Expected pulses: %d | Counted: %d | Success: %s",
                 test_cases[i].pulses, final_count,
                 (final_count == test_cases[i].pulses) ? "PASS" : "FAIL");
        ESP_LOGI(TAG, "      Calculated RPM: %.1f | Expected RPM: %.1f",
                 calculated_rpm, test_cases[i].frequency_hz * 60.0f);
        ESP_LOGI(TAG, "      Pulse interrupts: %d (expected ~%d) | RPM interrupts: %d",
                 pulse_event_count, test_cases[i].expected_interrupts, rpm_event_count);
        ESP_LOGI(TAG, "      Test duration: %.3f seconds", time_sec);
        ESP_LOGI(TAG, "");

        // Brief pause between tests
        vTaskDelay(pdMS_TO_TICKS(1500));
    }
}

/**
 * @brief Demonstrate real-time interrupt monitoring
 */
static void demonstrate_realtime_monitoring(void)
{
    ESP_LOGI(TAG, "Starting Real-time Interrupt Monitoring (20 seconds)");
    ESP_LOGI(TAG, "   Generating continuous 15 Hz signal (900 RPM @ 1PPR)");
    ESP_LOGI(TAG, "   Watch for interrupts every 10 pulses!");

    // Reset counters
    pulse_event_count = 0;
    rpm_event_count = 0;
    tachometer_clear_count(tachometer);

    // Start continuous pulse generation
    volatile bool simulation_running = true;
    TaskHandle_t sim_task = pcnt_simulator_start_continuous(PULSE_OUTPUT_GPIO, 15, &simulation_running);

    if (sim_task == NULL) {
        ESP_LOGE(TAG, "Failed to start continuous simulation");
        return;
    }

    // Monitor for 20 seconds, printing status every 2 seconds
    for (int interval = 1; interval <= 10; interval++) {
        vTaskDelay(pdMS_TO_TICKS(2000));  // 2 second intervals

        // Get current count directly
        int current_count = 0;
        tachometer_get_pulse_count(tachometer, &current_count);

        // Calculate average frequency
        float elapsed_sec = interval * 2.0f;
        float avg_freq = (float)current_count / elapsed_sec;
        float avg_rpm = avg_freq * 60.0f;

        // Show interrupt activity (interrupts per 2-second period)
        static int last_pulse_events = 0;
        static int last_rpm_events = 0;
        int new_pulse_events = pulse_event_count - last_pulse_events;
        int new_rpm_events = rpm_event_count - last_rpm_events;
        last_pulse_events = pulse_event_count;
        last_rpm_events = rpm_event_count;

        ESP_LOGI(TAG, "   [%2.0fs] Count: %4d | Avg: %5.1f Hz (%4.0f RPM) | IRQs: +%d pulse, +%d RPM (total: %d/%d)",
                 elapsed_sec, current_count, avg_freq, avg_rpm,
                 new_pulse_events, new_rpm_events, pulse_event_count, rpm_event_count);
    }

    // Stop simulation
    simulation_running = false;
    vTaskDelay(pdMS_TO_TICKS(200));  // Give task time to finish

    ESP_LOGI(TAG, "Real-time interrupt monitoring completed");
    ESP_LOGI(TAG, "   Total pulse interrupts: %d", pulse_event_count);
    ESP_LOGI(TAG, "   Total RPM interrupts: %d", rpm_event_count);
}

/**
 * @brief Demonstrate tachometer operations (start/stop/clear)
 */
static void demonstrate_tachometer_operations(void)
{
    ESP_LOGI(TAG, "Demonstrating Tachometer Operations");

    // Test 1: Monitoring control
    ESP_LOGI(TAG, "   Test 1: Stop and restart monitoring");
    tachometer_stop_monitoring(tachometer);
    pulse_event_count = 0;
    rpm_event_count = 0;

    pcnt_simulator_generate_pulses(PULSE_OUTPUT_GPIO, 30, 20);
    vTaskDelay(pdMS_TO_TICKS(200));

        ESP_LOGI(TAG, "      Interrupts while monitoring stopped: Pulse=%d, RPM=%d %s",
             pulse_event_count, rpm_event_count,
             (pulse_event_count == 0 && rpm_event_count == 0) ? "PASS" : "FAIL");

    // Test 2: Resume monitoring
    ESP_LOGI(TAG, "   Test 2: Resume monitoring");
    tachometer_start_monitoring(tachometer);
    pulse_event_count = 0;
    rpm_event_count = 0;

    pcnt_simulator_generate_pulses(PULSE_OUTPUT_GPIO, 25, 20);
    vTaskDelay(pdMS_TO_TICKS(200));

        ESP_LOGI(TAG, "      Interrupts after resume: Pulse=%d, RPM=%d %s",
             pulse_event_count, rpm_event_count,
             (pulse_event_count > 0 || rpm_event_count > 0) ? "PASS" : "FAIL");

    // Test 3: Clear counter
    ESP_LOGI(TAG, "   Test 3: Clear pulse counter");
    int count_before_clear = 0;
    tachometer_get_pulse_count(tachometer, &count_before_clear);

    tachometer_clear_count(tachometer);

    int count_after_clear = 0;
    tachometer_get_pulse_count(tachometer, &count_after_clear);
        ESP_LOGI(TAG, "      Count before: %d, after clear: %d %s",
             count_before_clear, count_after_clear,
             (count_after_clear == 0) ? "PASS" : "FAIL");

    ESP_LOGI(TAG, "Tachometer operations test completed");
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
        int random_duration_ms = 500 + (esp_random() % 2000);  // 0.5-2.5 seconds
        int motor_speed_hz = 15 + (esp_random() % 20);         // 15-35 Hz (varying speeds)
        int expected_pulses = (motor_speed_hz * random_duration_ms) / 1000;

        ESP_LOGI(TAG, "   MOTOR STARTS! Speed: %d Hz, Duration: %.1f sec, Expected pulses: ~%d",
                 motor_speed_hz, random_duration_ms / 1000.0f, expected_pulses);

        uint64_t motor_start_time = esp_timer_get_time();

        // Start continuous motor simulation
        volatile bool motor_running = true;
        TaskHandle_t motor_task = pcnt_simulator_start_continuous(PULSE_OUTPUT_GPIO, motor_speed_hz, &motor_running);

        if (motor_task == NULL) {
            ESP_LOGE(TAG, "Failed to start motor simulation");
            continue;
        }

        // Let motor run for the random duration
        vTaskDelay(pdMS_TO_TICKS(random_duration_ms));

        // Stop motor
        motor_running = false;
        vTaskDelay(pdMS_TO_TICKS(100));  // Give task time to finish

        uint64_t motor_stop_time = esp_timer_get_time();
        float actual_duration = (motor_stop_time - motor_start_time) / 1000000.0f;

                // Get final pulse count
        int final_count = 0;
        tachometer_get_pulse_count(tachometer, &final_count);

        // Calculate actual RPM
        float actual_rpm = tachometer_calculate_rpm(tachometer, final_count, motor_stop_time - motor_start_time);

        ESP_LOGI(TAG, "   MOTOR STOPPED! Duration: %.2f sec, Pulses: %d (expected ~%d), RPM: %.1f",
                 actual_duration, final_count, expected_pulses, actual_rpm);
        ESP_LOGI(TAG, "   Pulse Accuracy: %s",
                 (abs(final_count - expected_pulses) <= 3) ? "ACCURATE" : "CHECK CALCULATION");
        ESP_LOGI(TAG, "   Interrupt Response: %d pulse events, %d RPM events",
                 pulse_event_count, rpm_event_count);
        ESP_LOGI(TAG, "   Immediate Detection: %s",
                 (pulse_event_count > 0) ? "SUCCESS - Caught instantly!" : "MISSED");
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
    ESP_LOGI(TAG, "   - Interrupt-based pulse counting with immediate response");
    ESP_LOGI(TAG, "   - Real-time RPM calculation triggered by pulse events");
    ESP_LOGI(TAG, "   - Configurable watch points for interrupt frequency control");
    ESP_LOGI(TAG, "   - Square wave pulse generation for testing (no external HW needed)");
    ESP_LOGI(TAG, "   - Pulse and RPM callback demonstrations");
    ESP_LOGI(TAG, "   - Window blind motor simulation with random start times");
    ESP_LOGI(TAG, "");

    // Initialize interrupt-based tachometer
    esp_err_t ret = init_interrupt_tachometer();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize tachometer: %s", esp_err_to_name(ret));
        return;
    }

        // Run demonstrations
    demonstrate_interrupt_counting();
    vTaskDelay(pdMS_TO_TICKS(2000));

    demonstrate_tachometer_operations();
    vTaskDelay(pdMS_TO_TICKS(2000));

    demonstrate_realtime_monitoring();
    vTaskDelay(pdMS_TO_TICKS(2000));

    demonstrate_blind_motor_simulation();

    // Cleanup
    cleanup_tachometer();

    ESP_LOGI(TAG, "");
    ESP_LOGI(TAG, "Interrupt-Based Tachometer Example Completed!");
    ESP_LOGI(TAG, "");
    ESP_LOGI(TAG, "Key Takeaways:");
    ESP_LOGI(TAG, "   - Interrupts provide immediate response to pulse events");
    ESP_LOGI(TAG, "   - Watch points control interrupt frequency (every N pulses)");
    ESP_LOGI(TAG, "   - Callbacks enable real-time processing without polling");
    ESP_LOGI(TAG, "   - PCNT hardware counts pulses with zero CPU overhead");
    ESP_LOGI(TAG, "   - Perfect for applications requiring immediate response to events");
    ESP_LOGI(TAG, "   - Square waves can arrive at any moment and be handled instantly!");
    ESP_LOGI(TAG, "   - Window blind motors (or any random-start devices) detected immediately!");
}