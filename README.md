# ESP32 Tachometer & PCNT Examples

High-performance pulse counting examples for ESP32 using the hardware Pulse Counter (PCNT) peripheral to count square wave pulses, measure frequency, and calculate RPM.

## 🎯 Examples Included

### 1. **PCNT Rising Edge Counter** (`pcnt_rising_edge_example.c`)
A focused example demonstrating pure PCNT rising edge counting with built-in signal simulation.

### 2. **Advanced Tachometer Component** (`tachometer.c` + `tachometer.h`)
Complete tachometer library with automatic RPM monitoring and callbacks.

## Features

- 🚀 **Hardware-based counting** - Uses ESP32's PCNT peripheral for zero CPU overhead
- ⚡ **High frequency support** - Count pulses up to 80MHz+
- 🎯 **Flexible configuration** - Count rising, falling, or both edges
- 🔧 **Glitch filtering** - Built-in noise immunity
- 📊 **Real-time RPM calculation** - Automatic RPM monitoring with callbacks
- 💤 **Low power** - Continues counting during light sleep
- 🎛️ **Multiple units** - Support for multiple independent tachometers

## 🚀 Quick Start

### Running the PCNT Rising Edge Example

1. **Hardware Setup:**
   ```
   Connect GPIO 2 (output) to GPIO 0 (input) with a jumper wire
   ```

2. **Build and Flash:**
   ```bash
   # In the tachometer/ directory
   idf.py build flash monitor
   ```

3. **What You'll See:**
   - Automatic pulse generation and counting
   - Rising edge detection demonstration
   - Real-time frequency and RPM calculation
   - PCNT operation tests (start/stop/clear)

### Advanced Tachometer Usage

```c
#include "tachometer.h"

// Configure tachometer
tachometer_config_t config = TACHOMETER_DEFAULT_CONFIG();
config.signal_gpio = GPIO_NUM_0;              // Your square wave input pin
config.pulses_per_revolution = 1;             // Pulses per full revolution
config.sample_period_ms = 1000;               // RPM update period

// Create and start tachometer
tachometer_handle_t tach;
tachometer_new(&config, &tach);
tachometer_start(tach);

// Get RPM reading
tachometer_rpm_data_t rpm_data;
tachometer_get_rpm(tach, &rpm_data);
printf("RPM: %.2f\\n", rpm_data.rpm);

// Cleanup
tachometer_stop(tach);
tachometer_del(tach);
```

### Automatic RPM Monitoring

```c
// Callback function for RPM updates
bool rpm_callback(tachometer_handle_t tach, const tachometer_rpm_data_t *data, void *user_data) {
    printf("Auto RPM: %.2f\\n", data->rpm);
    return false;
}

// Register callback and start monitoring
tachometer_event_callbacks_t callbacks = { .on_rpm_update = rpm_callback };
tachometer_register_event_callbacks(tach, &callbacks, NULL);
tachometer_start_monitoring(tach);  // Automatic RPM updates every sample_period_ms
```

## Configuration Options

| Parameter | Description | Example |
|-----------|-------------|---------|
| `signal_gpio` | GPIO pin for square wave input | `GPIO_NUM_0` |
| `pulses_per_revolution` | Pulses per full rotation | `1` (basic), `48` (encoder) |
| `count_rising_edge` | Count rising edges | `true` |
| `count_falling_edge` | Count falling edges | `false` |
| `sample_period_ms` | RPM calculation period | `1000` (1 second) |
| `glitch_filter_ns` | Noise filter in nanoseconds | `1000` (1µs) |
| `low_limit` / `high_limit` | Counter overflow limits | `-1000` / `1000` |

## Common Use Cases

### 1. Simple Frequency Counter
```c
tachometer_config_t config = TACHOMETER_DEFAULT_CONFIG();
config.signal_gpio = GPIO_NUM_0;
config.pulses_per_revolution = 1;     // Each pulse = 1 revolution
config.count_rising_edge = true;
config.count_falling_edge = false;
```

### 2. Rotary Encoder (Quadrature)
```c
// For quadrature encoders, you'd typically use both A and B channels
// This example shows single-channel counting
tachometer_config_t config = TACHOMETER_DEFAULT_CONFIG();
config.signal_gpio = GPIO_NUM_0;      // Channel A
config.pulses_per_revolution = 48;    // PPR of your encoder
config.count_rising_edge = true;
config.count_falling_edge = true;     // Both edges for higher resolution
```

### 3. Motor RPM Monitoring
```c
tachometer_config_t config = TACHOMETER_DEFAULT_CONFIG();
config.signal_gpio = GPIO_NUM_0;
config.pulses_per_revolution = 4;     // Motor with 4 pulses/rev
config.sample_period_ms = 200;        // Fast updates for control loops
config.glitch_filter_ns = 500;        // Short filter for high-speed signals
```

## Hardware Setup

1. **Connect your square wave signal** to the configured GPIO pin
2. **Ensure proper signal levels** - 3.3V logic levels for ESP32
3. **Add pull-up resistors** if needed for open-collector outputs
4. **Ground reference** - Ensure common ground between ESP32 and signal source

## API Reference

### Core Functions
- `tachometer_new()` - Create tachometer instance
- `tachometer_del()` - Delete tachometer instance
- `tachometer_start()` / `tachometer_stop()` - Control counting
- `tachometer_get_rpm()` - Get current RPM measurement
- `tachometer_get_pulse_count()` - Get raw pulse count
- `tachometer_clear_count()` - Reset pulse counter

### Event Monitoring
- `tachometer_register_event_callbacks()` - Register RPM update callbacks
- `tachometer_start_monitoring()` / `tachometer_stop_monitoring()` - Auto RPM updates

## Examples

Run the complete example:
```c
void app_main(void) {
    tachometer_example_main();
}
```

The example includes:
- Basic manual RPM readings
- Automatic monitoring with callbacks
- Motor RPM monitoring setup
- Built-in square wave simulator for testing

## Supported Targets

| ESP32 | ESP32-S2 | ESP32-S3 | ESP32-C6 | ESP32-H2 | ESP32-P4 |
|-------|----------|----------|----------|----------|----------|
| ✅    | ✅       | ✅       | ✅       | ✅       | ✅       |

## Performance

- **Maximum frequency**: 80MHz+ (hardware limited)
- **CPU overhead**: Near zero (hardware counting)
- **Memory usage**: ~200 bytes per tachometer instance
- **Accuracy**: Limited by sample period and pulse resolution

## Tips & Best Practices

1. **Choose appropriate sample period** - Longer periods = better accuracy for low RPM
2. **Use glitch filtering** - Eliminates electrical noise and false triggers
3. **Count both edges** - Doubles resolution for better precision
4. **Monitor overflow** - Set appropriate high/low limits for your application
5. **Power management** - PCNT continues during light sleep, perfect for battery applications

## License

Apache License 2.0 - See LICENSE file for details.