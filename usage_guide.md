# ESP32 PCNT Rising Edge Counter - Usage Guide

## 🎯 What This Example Demonstrates

This example shows how to use ESP32's **Pulse Counter (PCNT)** peripheral for counting rising edges of square wave signals - perfect for tachometer, frequency counter, and RPM measurement applications.

## 🔧 Hardware Setup

### Simple Setup (Self-Contained)
```
ESP32 Board
├── GPIO 2 (Output) ──┐
│                     │ (Jumper Wire)
└── GPIO 0 (Input)  ──┘
```

### External Signal Setup
```
External Square Wave Source
└── Signal Output ────► GPIO 0 (ESP32 Input)
                       (3.3V logic levels)
```

## 📋 Example Features

### 1. **Pure PCNT Rising Edge Counting**
- Configures PCNT to count **only rising edges**
- Ignores falling edges for clean frequency measurement
- Hardware-based counting (zero CPU overhead)

### 2. **Built-in Signal Simulation**
- Generates test square waves on GPIO 2
- Multiple frequency tests (5Hz to 50Hz)
- Controlled pulse generation for verification

### 3. **Real-time Monitoring**
- Live frequency measurement
- RPM calculation (assuming 1 pulse per revolution)
- Continuous 30-second monitoring demonstration

### 4. **PCNT Operation Tests**
- Start/Stop counting control
- Counter clear operations
- Verification of correct behavior

## 📊 Expected Output

```
I (1234) pcnt_rising_edge: 🚀 ESP32 PCNT Rising Edge Counter Example

I (1245) pcnt_rising_edge: 📋 Test 1: Low frequency test - 10 pulses at 5 Hz
I (1267) pcnt_rising_edge:    📊 Results:
I (1268) pcnt_rising_edge:       Expected pulses: 10 | Counted: 10 | Success: ✅
I (1275) pcnt_rising_edge:       Time: 2.003 sec | Measured freq: 4.99 Hz | RPM (1PPR): 299

I (2345) pcnt_rising_edge: 🔄 Starting Real-time Monitoring (30 seconds)
I (3456) pcnt_rising_edge:    [1s] Count: 15 | Instant: 15.0 Hz (900 RPM) | Average: 15.0 Hz (900 RPM)
I (4567) pcnt_rising_edge:    [2s] Count: 30 | Instant: 15.1 Hz (906 RPM) | Average: 15.0 Hz (900 RPM)
```

## 🎛️ Key Configuration

### PCNT Edge Detection Setup
```c
// Count RISING edges only
pcnt_channel_set_edge_action(pcnt_channel,
    PCNT_CHANNEL_EDGE_ACTION_INCREASE,  // Rising edge: count up
    PCNT_CHANNEL_EDGE_ACTION_HOLD);     // Falling edge: no action
```

### Glitch Filter (Optional)
```c
pcnt_glitch_filter_config_t filter_config = {
    .max_glitch_ns = 1000,  // 1µs glitch filter
};
```

## 🔢 Frequency & RPM Calculation

### Basic Frequency Measurement
```c
float frequency_hz = pulse_count / time_period_seconds;
```

### RPM Calculation
```c
float rpm = frequency_hz * 60.0f / pulses_per_revolution;

// Examples:
// 1 pulse/rev:  15 Hz → 900 RPM
// 4 pulses/rev: 60 Hz → 900 RPM
// 48 pulses/rev: 720 Hz → 900 RPM
```

## ⚡ Performance Characteristics

| Parameter | Value |
|-----------|-------|
| **Max Frequency** | 80+ MHz (hardware limited) |
| **CPU Overhead** | Zero (hardware counting) |
| **Accuracy** | ±1 pulse (hardware precision) |
| **Memory Usage** | ~100 bytes (minimal) |
| **Power Consumption** | Ultra-low (continues in light sleep) |

## 🛠️ Common Applications

### 1. **Motor RPM Monitoring**
```c
// Motor with Hall sensor: 1 pulse per revolution
frequency_hz = pulse_count / sample_time;
motor_rpm = frequency_hz * 60.0f;
```

### 2. **Rotary Encoder Counting**
```c
// Encoder with 48 pulses per revolution
encoder_rpm = (pulse_count / 48.0f) * 60.0f / sample_time;
```

### 3. **Frequency Counter**
```c
// Simple frequency measurement
signal_frequency = pulse_count / measurement_period;
```

## 🔍 Troubleshooting

### No Pulse Counts
- ✅ Check GPIO connections (GPIO 2 → GPIO 0)
- ✅ Verify 3.3V signal levels
- ✅ Ensure PCNT is started: `pcnt_unit_start()`

### Incorrect Count
- ✅ Check edge action configuration
- ✅ Verify signal timing and frequency
- ✅ Consider adding glitch filter for noisy signals

### High Frequency Issues
- ✅ Reduce glitch filter time for fast signals
- ✅ Check signal rise/fall times
- ✅ Ensure proper grounding

## 💡 Tips for Real Applications

1. **Choose appropriate sample periods** - Longer = better accuracy for low frequencies
2. **Use glitch filtering** - Essential for noisy industrial environments
3. **Monitor overflow** - Set appropriate high/low limits
4. **Consider both edges** - Double resolution for precision applications
5. **Power management** - PCNT continues during ESP32 light sleep

## 🎓 Next Steps

After running this example, you can:
- Modify GPIO pins for your hardware
- Adjust frequency ranges for your application
- Integrate with motor control systems
- Add LCD/display for RPM monitoring
- Implement data logging and analysis
- Scale to multiple PCNT units for multi-channel counting

This example provides the foundation for any ESP32 pulse counting application! 🚀