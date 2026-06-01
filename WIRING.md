# Smart Watch — Wiring Guide

## Components
| Component | Role |
|-----------|------|
| ESP32 DevKit V1 | Brain + WiFi |
| MPU-9250/6500 | Accelerometer + Gyroscope (steps, motion) |
| GY-906 (MLX90614) | Non-contact IR temperature sensor |
| MH-ET LIVE MAX30102 | Heart rate + SpO2 |
| TTP-223B | Capacitive touch button |
| OV3660 | Camera for food scanning |

---

## Power
| Pin | Connect to |
|-----|------------|
| ESP32 3V3 | All sensor VCC |
| ESP32 GND | All sensor GND |

> ⚠️ GY-906 note: some breakout boards have 5V pull-ups on SDA/SCL. If yours does, connect its VCC to 3.3V — the pull-ups go to VCC, keeping them at 3.3V safe for ESP32.

---

## I2C Sensor Bus (custom pins — avoids camera conflict)
| Signal | ESP32 GPIO |
|--------|-----------|
| SDA    | GPIO **13** |
| SCL    | GPIO **15** |

All three I2C sensors share this bus (different addresses):
| Sensor | I2C Address |
|--------|-------------|
| MPU-9250 | 0x68 (AD0→GND) or 0x69 (AD0→3V3) |
| MLX90614 (GY-906) | 0x5A (fixed) |
| MAX30102 | 0x57 (fixed) |

### MPU-9250/6500 Wiring
```
VCC  → 3V3
GND  → GND
SDA  → GPIO13
SCL  → GPIO15
AD0  → GND        (sets address to 0x68)
INT  → not connected (optional: GPIO14)
```

### GY-906 (MLX90614) Wiring
```
VCC  → 3V3
GND  → GND
SDA  → GPIO13
SCL  → GPIO15
```

### MAX30102 Wiring
```
VIN  → 3V3
GND  → GND
SDA  → GPIO13
SCL  → GPIO15
INT  → not connected (optional: GPIO16)
```

---

## TTP-223B Touch Sensor
```
VCC  → 3V3
GND  → GND
SIG  → GPIO12
```
- Short press (<1s) → health reading + Supabase upload
- Long press (>1s)  → food photo + food model API call

---

## OV3660 Camera (DVP parallel bus)
The camera uses its own I2C (SIOD/SIOC) separate from the sensor bus.

```
PWDN   → GPIO32
RESET  → 3V3  (or NC)
XCLK   → GPIO0   ← also the BOOT pin; safe after boot
SIOD   → GPIO26  (camera's own I2C, NOT sensor bus)
SIOC   → GPIO27  (camera's own I2C, NOT sensor bus)
D0     → GPIO5
D1     → GPIO18
D2     → GPIO19
D3     → GPIO21
D4     → GPIO36  (input-only GPIO)
D5     → GPIO39  (input-only GPIO)
D6     → GPIO34  (input-only GPIO)
D7     → GPIO35  (input-only GPIO)
VSYNC  → GPIO25
HREF   → GPIO23
PCLK   → GPIO22
VCC    → 3V3
GND    → GND
```

---

## GPIO Summary
| GPIO | Used for |
|------|----------|
| 0  | Camera XCLK |
| 2  | Status LED (built-in) |
| 5  | Camera D0 |
| 12 | TTP-223B touch input |
| 13 | Sensor I2C SDA |
| 15 | Sensor I2C SCL |
| 18 | Camera D1 |
| 19 | Camera D2 |
| 21 | Camera D3 |
| 22 | Camera PCLK |
| 23 | Camera HREF |
| 25 | Camera VSYNC |
| 26 | Camera SIOD |
| 27 | Camera SIOC |
| 32 | Camera PWDN |
| 34 | Camera D6 (input-only) |
| 35 | Camera D7 (input-only) |
| 36 | Camera D4 (input-only) |
| 39 | Camera D5 (input-only) |

**Free GPIOs:** 1(TX), 3(RX), 4, 14, 16, 17, 33

---

## Known Difficulties

### 1. GPIO Conflicts (Camera vs I2C) ★★★
The camera DVP bus uses GPIO21 and GPIO22, which are the default ESP32 I2C pins.
**Fix:** The firmware uses `Wire(1)` on GPIO13/GPIO15 for all sensors — already handled.

### 2. GPIO0 Boot Behavior ★★
GPIO0 is used for camera XCLK AND as the BOOT pin.
During programming (flashing) it must be LOW. At runtime it's fine as XCLK output.
**Fix:** Disconnect the camera or press BOOT button only when uploading firmware, not during normal operation.

### 3. GY-906 Voltage Levels ★★
MLX90614 can operate at 3.3V or 5V. Some GY-906 boards have 4.7kΩ pull-ups to VCC.
If VCC = 5V, the pull-ups drive SDA/SCL to 5V → damages ESP32.
**Fix:** Power the GY-906 at 3.3V only, or desolder its pull-up resistors and add 4.7kΩ to 3.3V.

### 4. MAX30102 Placement ★★★
For accurate readings, the sensor must be pressed against skin (wrist).
Any ambient light leakage gives wrong heart rate values.
**Fix:** Enclose the sensor in an opaque housing; use the built-in ambient cancellation in the SparkFun library.

### 5. SpO2 Calibration ★★
The firmware uses an empirical formula for SpO2. Real medical devices have factory calibration.
**Fix:** This is acceptable for a graduation project — display as "estimated SpO2" in your Flutter app.

### 6. OV3660 Module Type ★
The OV3660 has a 24-pin FPC connector, hard to prototype directly.
If you have an M5Camera-X module, wiring is pre-done. If bare sensor, you need the FPC breakout.
**Fix:** Use an M5Camera-X module, or an ESP32-CAM with OV2640 (pin-compatible, same DVP bus).

### 7. ESP32 RAM for Camera ★★
Without PSRAM, the ESP32 DevKit V1 (~320 kB RAM) limits you to QVGA (320×240) JPEG.
The food model works fine at this resolution for detection.
**Fix:** Already handled in firmware (auto-detects PSRAM, uses QVGA fallback).

### 8. Deep Sleep + GPIO12 ★
GPIO12 is used for flash voltage strapping on some ESP32 variants.
If your board doesn't boot after sleep, move TTP-223B to GPIO4 and update TOUCH_PIN in config.h.

---

## Arduino IDE Setup
1. Board: **ESP32 Dev Module**
2. Partition scheme: **Huge APP (3MB No OTA)** — required for camera + all libs
3. Upload speed: 115200 or 921600
4. Flash frequency: 80MHz

## Required Libraries (Library Manager)
```
MPU9250_asukiaaa     (by asukiaaa)
Adafruit MLX90614    (by Adafruit)
SparkFun MAX3010x    (by SparkFun Electronics)
ArduinoJson          (by Benoit Blanchon, v6.x)
```
The ESP32 core (esp_camera.h, WiFi.h, HTTPClient.h) comes with the ESP32 board package.
