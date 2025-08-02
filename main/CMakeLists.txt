# SPDX-FileCopyrightText: 2024 Espressif Systems (Shanghai) CO LTD
# SPDX-License-Identifier: Apache-2.0

# Main component for ESP32 Tachometer Example
# Contains PCNT rising edge counting and simulation utilities

idf_component_register(
    SRCS "main.c"
         "pcnt_simulator.c"
         "tachometer.c"
         "tachometer_example.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp_driver_pcnt esp_driver_gpio esp_timer
    REQUIRES log
)