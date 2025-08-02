# SPDX-FileCopyrightText: 2024 Espressif Systems (Shanghai) CO LTD
# SPDX-License-Identifier: Apache-2.0

# ESP32 Tachometer Example Project
# Demonstrates PCNT-based pulse counting for square wave signals

cmake_minimum_required(VERSION 3.16)

# Set the components to include in the build
set(COMPONENTS main)

# Include ESP-IDF project configuration
include($ENV{IDF_PATH}/tools/cmake/project.cmake)

# Define the project
project(tachometer_example)