/*
 * SPDX-FileCopyrightText: 2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/**
 * @brief Simple PCNT Rising Edge Counter Example
 *
 * This example demonstrates:
 * - PCNT initialization for counting rising edges only
 * - Square wave signal generation for testing
 * - Real-time pulse counting and frequency measurement
 * - Basic tachometer/RPM calculation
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
#include "pcnt_simulator.h"

static const char *TAG = "pcnt_rising_edge";

// GPIO Configuration
#define PULSE_OUTPUT_GPIO    GPIO_NUM_2    // Square wave generator
#define PULSE_INPUT_GPIO     GPIO_NUM_0    // PCNT input (connect to GPIO 2)

// PCNT Configuration
#define PCNT_HIGH_LIMIT      10000
#define PCNT_LOW_LIMIT      -10000

// Global handles
static pcnt_unit_handle_t pcnt_unit = NULL;
static pcnt_channel_handle_t pcnt_channel = NULL;

/**
 * @brief Initialize PCNT unit for rising edge counting
 */
static esp_err_t init_pcnt_rising_edge(void)
{
    ESP_LOGI(TAG, "🔧 Initializing PCNT for rising edge counting");

    // Create PCNT unit
    pcnt_unit_config_t unit_config = {
        .high_limit = PCNT_HIGH_LIMIT,
        .low_limit = PCNT_LOW_LIMIT,
        .intr_priority = 0,
    };
    ESP_RETURN_ON_ERROR(pcnt_new_unit(&unit_config, &pcnt_unit), TAG, "Failed to create PCNT unit");

    // Optional: Set glitch filter to ignore noise
    pcnt_glitch_filter_config_t filter_config = {
        .max_glitch_ns = 1000,  // 1µs glitch filter
    };
    ESP_RETURN_ON_ERROR(pcnt_unit_set_glitch_filter(pcnt_unit, &filter_config), TAG, "Failed to set filter");

    // Create PCNT channel
    pcnt_chan_config_t chan_config = {
        .edge_gpio_num = PULSE_INPUT_GPIO,
        .level_gpio_num = -1,  // Not using level detection
    };
    ESP_RETURN_ON_ERROR(pcnt_new_channel(pcnt_unit, &chan_config, &pcnt_channel), TAG, "Failed to create channel");

    // ⭐ KEY CONFIGURATION: Count ONLY rising edges ⭐
    ESP_RETURN_ON_ERROR(pcnt_channel_set_edge_action(pcnt_channel,
                                                     PCNT_CHANNEL_EDGE_ACTION_INCREASE,  // Rising edge: count up
                                                     PCNT_CHANNEL_EDGE_ACTION_HOLD),     // Falling edge: no action
                        TAG, "Failed to set edge actions");

    // Level actions (not used for simple edge counting)
    ESP_RETURN_ON_ERROR(pcnt_channel_set_level_action(pcnt_channel,
                                                      PCNT_CHANNEL_LEVEL_ACTION_KEEP,    // Low level: keep
                                                      PCNT_CHANNEL_LEVEL_ACTION_KEEP),   // High level: keep
                        TAG, "Failed to set level actions");

    // Enable and start PCNT
    ESP_RETURN_ON_ERROR(pcnt_unit_enable(pcnt_unit), TAG, "Failed to enable PCNT");
    ESP_RETURN_ON_ERROR(pcnt_unit_start(pcnt_unit), TAG, "Failed to start PCNT");

    ESP_LOGI(TAG, "✅ PCNT initialized - counting rising edges on GPIO %d", PULSE_INPUT_GPIO);
    return ESP_OK;
}

/**
 * @brief Demonstrate different pulse counting scenarios
 */
static void demonstrate_rising_edge_counting(void)
{
    ESP_LOGI(TAG, "🎯 Starting Rising Edge Counting Demonstration");
    ESP_LOGI(TAG, "");

    // Initialize simulator GPIO
    pcnt_simulator_init_gpio(PULSE_OUTPUT_GPIO);

    // Clear counter to start fresh
    pcnt_unit_clear_count(pcnt_unit);

    struct {
        int pulses;
        int frequency_hz;
        int expected_rpm_1ppr;  // RPM assuming 1 pulse per revolution
        const char* description;
    } test_cases[] = {
        {10, 5, 300, "Low frequency test - 10 pulses at 5 Hz"},
        {20, 10, 600, "Medium frequency test - 20 pulses at 10 Hz"},
        {50, 25, 1500, "High frequency test - 50 pulses at 25 Hz"},
        {100, 50, 3000, "Very high frequency test - 100 pulses at 50 Hz"}
    };

    int num_tests = sizeof(test_cases) / sizeof(test_cases[0]);

    for (int i = 0; i < num_tests; i++) {
        ESP_LOGI(TAG, "📋 Test %d: %s", i + 1, test_cases[i].description);

        // Record starting count and time
        int start_count = 0;
        pcnt_unit_get_count(pcnt_unit, &start_count);
        uint64_t start_time = esp_timer_get_time();

        // Generate test pulses
        ESP_LOGI(TAG, "   🔄 Generating %d pulses at %d Hz...", test_cases[i].pulses, test_cases[i].frequency_hz);
        pcnt_simulator_generate_pulses(PULSE_OUTPUT_GPIO, test_cases[i].pulses, test_cases[i].frequency_hz);

        // Small delay to ensure all pulses are counted
        vTaskDelay(pdMS_TO_TICKS(100));

        // Read final count and calculate results
        int end_count = 0;
        pcnt_unit_get_count(pcnt_unit, &end_count);
        uint64_t end_time = esp_timer_get_time();

        int counted_pulses = end_count - start_count;
        float time_sec = (end_time - start_time) / 1000000.0f;
        float measured_freq = counted_pulses / time_sec;
        float rpm_1ppr = measured_freq * 60.0f;

        // Display results
        ESP_LOGI(TAG, "   📊 Results:");
        ESP_LOGI(TAG, "      Expected pulses: %d | Counted: %d | Success: %s",
                 test_cases[i].pulses, counted_pulses,
                 (counted_pulses == test_cases[i].pulses) ? "✅" : "❌");
        ESP_LOGI(TAG, "      Time: %.3f sec | Measured freq: %.2f Hz | RPM (1PPR): %.0f",
                 time_sec, measured_freq, rpm_1ppr);
        ESP_LOGI(TAG, "");

        // Brief pause between tests
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

/**
 * @brief Demonstrate real-time monitoring
 */
static void demonstrate_realtime_monitoring(void)
{
    ESP_LOGI(TAG, "🔄 Starting Real-time Monitoring (30 seconds)");
    ESP_LOGI(TAG, "   Generating continuous 15 Hz signal (900 RPM @ 1PPR)");

    // Start continuous pulse generation
    volatile bool simulation_running = true;
    TaskHandle_t sim_task = pcnt_simulator_start_continuous(PULSE_OUTPUT_GPIO, 15, &simulation_running);

    if (sim_task == NULL) {
        ESP_LOGE(TAG, "Failed to start continuous simulation");
        return;
    }

    // Clear counter for monitoring
    pcnt_unit_clear_count(pcnt_unit);

    // Monitor for 30 seconds
    int last_count = 0;
    uint64_t last_time = esp_timer_get_time();

    for (int second = 1; second <= 30; second++) {
        vTaskDelay(pdMS_TO_TICKS(1000));

        // Read current count
        int current_count = 0;
        pcnt_unit_get_count(pcnt_unit, &current_count);
        uint64_t current_time = esp_timer_get_time();

        // Calculate instantaneous frequency
        int pulse_diff = current_count - last_count;
        float time_diff_sec = (current_time - last_time) / 1000000.0f;
        float instant_freq = pulse_diff / time_diff_sec;
        float instant_rpm = instant_freq * 60.0f;

        // Calculate average frequency
        float avg_freq = (float)current_count / second;
        float avg_rpm = avg_freq * 60.0f;

        ESP_LOGI(TAG, "   [%2ds] Count: %4d | Instant: %5.1f Hz (%4.0f RPM) | Average: %5.1f Hz (%4.0f RPM)",
                 second, current_count, instant_freq, instant_rpm, avg_freq, avg_rpm);

        last_count = current_count;
        last_time = current_time;
    }

    // Stop simulation
    simulation_running = false;
    vTaskDelay(pdMS_TO_TICKS(100));  // Give task time to finish

    ESP_LOGI(TAG, "✅ Real-time monitoring completed");
}

/**
 * @brief Demonstrate PCNT operations (start/stop/clear)
 */
static void demonstrate_pcnt_operations(void)
{
    ESP_LOGI(TAG, "🛠️  Demonstrating PCNT Operations");

    // Test 1: Counting while stopped
    ESP_LOGI(TAG, "   Test 1: Verifying PCNT doesn't count when stopped");
    pcnt_unit_stop(pcnt_unit);
    pcnt_unit_clear_count(pcnt_unit);

    pcnt_simulator_generate_pulses(PULSE_OUTPUT_GPIO, 20, 10);
    vTaskDelay(pdMS_TO_TICKS(100));

    int count_while_stopped = 0;
    pcnt_unit_get_count(pcnt_unit, &count_while_stopped);
    ESP_LOGI(TAG, "      Count while stopped: %d %s", count_while_stopped,
             (count_while_stopped == 0) ? "✅" : "❌");

    // Test 2: Resume counting
    ESP_LOGI(TAG, "   Test 2: Resume counting");
    pcnt_unit_start(pcnt_unit);

    pcnt_simulator_generate_pulses(PULSE_OUTPUT_GPIO, 15, 10);
    vTaskDelay(pdMS_TO_TICKS(100));

    int count_after_resume = 0;
    pcnt_unit_get_count(pcnt_unit, &count_after_resume);
    ESP_LOGI(TAG, "      Count after resume: %d %s", count_after_resume,
             (count_after_resume == 15) ? "✅" : "❌");

    // Test 3: Clear counter
    ESP_LOGI(TAG, "   Test 3: Clear counter");
    pcnt_unit_clear_count(pcnt_unit);

    int count_after_clear = 0;
    pcnt_unit_get_count(pcnt_unit, &count_after_clear);
    ESP_LOGI(TAG, "      Count after clear: %d %s", count_after_clear,
             (count_after_clear == 0) ? "✅" : "❌");

    ESP_LOGI(TAG, "✅ PCNT operations test completed");
}

/**
 * @brief Clean up PCNT resources
 */
static void cleanup_pcnt(void)
{
    if (pcnt_unit) {
        pcnt_unit_stop(pcnt_unit);
        pcnt_unit_disable(pcnt_unit);

        if (pcnt_channel) {
            pcnt_del_channel(pcnt_channel);
        }

        pcnt_del_unit(pcnt_unit);
    }

    ESP_LOGI(TAG, "🧹 PCNT resources cleaned up");
}

/**
 * @brief Main application entry point
 */
void app_main(void)
{
    ESP_LOGI(TAG, "🚀 ESP32 PCNT Rising Edge Counter Example");
    ESP_LOGI(TAG, "");
    ESP_LOGI(TAG, "📌 Hardware Setup:");
    ESP_LOGI(TAG, "   Connect GPIO %d (output) to GPIO %d (input) with a jumper wire",
             PULSE_OUTPUT_GPIO, PULSE_INPUT_GPIO);
    ESP_LOGI(TAG, "   Or connect external square wave source to GPIO %d", PULSE_INPUT_GPIO);
    ESP_LOGI(TAG, "");
    ESP_LOGI(TAG, "🎯 This example demonstrates:");
    ESP_LOGI(TAG, "   ✓ PCNT rising edge counting configuration");
    ESP_LOGI(TAG, "   ✓ Square wave pulse generation and simulation");
    ESP_LOGI(TAG, "   ✓ Frequency measurement from pulse counts");
    ESP_LOGI(TAG, "   ✓ RPM calculation for tachometer applications");
    ESP_LOGI(TAG, "   ✓ Real-time monitoring and PCNT operations");
    ESP_LOGI(TAG, "");

    // Initialize PCNT
    esp_err_t ret = init_pcnt_rising_edge();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "❌ Failed to initialize PCNT: %s", esp_err_to_name(ret));
        return;
    }

    // Run demonstrations
    demonstrate_rising_edge_counting();
    vTaskDelay(pdMS_TO_TICKS(2000));

    demonstrate_pcnt_operations();
    vTaskDelay(pdMS_TO_TICKS(2000));

    demonstrate_realtime_monitoring();

    // Cleanup
    cleanup_pcnt();

    ESP_LOGI(TAG, "");
    ESP_LOGI(TAG, "✨ PCNT Rising Edge Counter Example Completed!");
    ESP_LOGI(TAG, "");
    ESP_LOGI(TAG, "💡 Key Takeaways:");
    ESP_LOGI(TAG, "   • PCNT can count up to 80MHz+ frequencies with zero CPU overhead");
    ESP_LOGI(TAG, "   • Rising edge counting is perfect for simple frequency measurement");
    ESP_LOGI(TAG, "   • Glitch filtering helps eliminate noise in real-world signals");
    ESP_LOGI(TAG, "   • Real-time monitoring enables tachometer and RPM applications");
    ESP_LOGI(TAG, "   • Start/stop/clear operations provide flexible control");
}