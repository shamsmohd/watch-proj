# DIY Smart Health Watch — ESP32 Firmware

ESP32 firmware for a wearable health-tracking smartwatch, built as a graduation project.
The watch reads vital signs from a finger touch, uploads them to a shared Supabase
database, and can trigger a separate ESP32-CAM to photograph food for nutrition analysis.

This repo is **one of three** parts of the project, all sharing the same Supabase database:

| Project | Path | Role |
|---------|------|------|
| **watch-proj** (this repo) | `./` | ESP32 firmware — reads sensors, uploads to Supabase |
| **gp_pro** | `../gp_pro` | Flutter mobile app — displays health data live, manual entry |
| **food_model** | `../food_model` | FastAPI server — food detection (YOLOv8 + GPT-4o-mini), deployed at `https://ai-api-9005.onrender.com` |

---

## Table of Contents

1. [Hardware](#hardware)
2. [Sensors — What Each One Does](#sensors--what-each-one-does)
3. [Pin Map](#pin-map)
4. [Button Functions](#button-functions)
5. [Firmware Architecture](#firmware-architecture)
6. [How a Reading Works (end-to-end flow)](#how-a-reading-works-end-to-end-flow)
7. [Database Schema](#database-schema)
8. [First-Time Setup (Provisioning)](#first-time-setup-provisioning)
9. [Building & Flashing](#building--flashing)
10. [Required Libraries](#required-libraries)
11. [Troubleshooting](#troubleshooting)

---

## Hardware

The system uses **two separate ESP32 boards**, each with its own job:

| Board | Role | Notes |
|-------|------|-------|
| **ESP32 DevKit V1** (30-pin, CH340) | Health sensors + button | Runs the firmware in this repo |
| **ESP32-CAM** (AI-Thinker) | Food camera | Triggered over a wire by the DevKit V1 (firmware TBD) |

The DevKit V1 sleeps most of the time and wakes either on a **5-minute timer** or when the
**button is pressed**, takes a reading, uploads it, then goes back to sleep — this keeps
power draw low enough for battery operation.

---

## Sensors — What Each One Does

All three sensors sit on a shared **I2C bus** (GPIO13 = SDA, GPIO15 = SCL). Each has a
unique address so they don't collide.

| Sensor | Common name | I2C addr | What it measures | Code field(s) |
|--------|-------------|----------|------------------|---------------|
| **MAX30102** | Pulse oximeter | `0x57` | **Heart rate** (bpm) + **blood oxygen / SpO2** (%) | `heart_rate`, `spo2` |
| **MLX90614** | GY-906 IR thermometer | `0x5A` | **Body temperature** (°C, non-contact IR) + ambient temp | `temperature`, `ambient_temp` |
| **MPU-9250** | 9-axis IMU | `0x68` | **Acceleration** (g) + gyroscope → used for **step counting** | `accel_x/y/z`, `steps` |

### MAX30102 — Heart Rate & SpO2
A red + infrared LED shines into your fingertip; the sensor measures how much light is
reflected back. Blood pulsing through the finger changes the reflection, and that ripple
is the heartbeat. The **Maxim algorithm** (`spo2_algorithm.h`) processes 100 samples at
25 Hz (4 seconds) to compute both heart rate and SpO2. The firmware runs **two passes
(8 seconds total)** and averages the valid results for stability.

> **Why both LEDs matter:** SpO2 compares red vs. infrared absorption. Both LED amplitudes
> are driven at `0x24` — if they're too low, the DC signal looks fine but the actual pulse
> is too weak to detect (this was an early bug).

### MLX90614 (GY-906) — Temperature
A non-contact infrared thermometer. It reads the surface temperature of whatever it points
at (`readObjectTempC()`) plus the air temperature around it (`readAmbientTempC()`).
**Must be powered at 3.3V — never 5V.**

> **Naming gotcha:** the Adafruit library internally `#define`s `MLX90614_ADDR` as `0x2E`
> (an EEPROM register, *not* the bus address). To avoid the collision, this project uses
> `MLX_I2C_ADDR = 0x5A` for the actual I2C address.

### MPU-9250 — Motion & Steps
A 9-axis motion sensor (accelerometer + gyroscope + magnetometer). The firmware uses the
accelerometer magnitude to count steps: each time total acceleration crosses a threshold
(a footfall bounce), the step counter increments. The raw `accel_x/y/z` values are also
uploaded.

> **Init order matters:** the MPU is initialized *first* with 5 real reads. This "warms up"
> the I2C bus before the MLX90614 init, which otherwise sometimes returns NaN on a cold bus.

---

## Pin Map

**ESP32 DevKit V1** — custom I2C pins are used (GPIO13/15) instead of the default GPIO21/22,
because 21/22 conflict with the camera's DVP bus.

```
  GPIO13  → SDA   (shared: MAX30102, MLX90614, MPU-9250)
  GPIO15  → SCL   (shared: MAX30102, MLX90614, MPU-9250)
  GPIO4   → Push button   (other leg to GND, uses INPUT_PULLUP)
  GPIO16  → Camera trigger → wired to ESP32-CAM GPIO13
  GPIO2   → Onboard status LED (no wiring needed)
  3V3     → all sensor VCC (via breadboard + rail)
  GND     → all sensor GND (via breadboard − rail)
```

Sensor address pins: MPU-9250 `AD0 → GND` (sets addr `0x68`), `NCS → 3V3` (forces I2C mode).

See **`CONNECTION_SCHEMA.md`** for the full physical wiring diagram and **`WIRING.md`** for
breadboard layout and the GPIO-conflict explanation.

---

## Button Functions

A single push button on **GPIO4** (one leg to the pin, one to GND). Press types are
distinguished by how long it's held / how many times it's pressed:

| Press | Duration | Action |
|-------|----------|--------|
| **Short** | < 800 ms | Take a **health reading** (HR, SpO2, temp, steps) → upload to Supabase |
| **Long** | 0.8 – 3 s | **Reset the step counter** to zero |
| **Very long** | > 3 s | **Signal the ESP32-CAM** to take a food photo (GPIO16 pulse) |
| **Double** | two short presses | **Config reset** — clears WiFi + UUID from flash, restarts into setup mode |

Plus a boot-time gesture: **hold the button while powering on for 5 s** → also triggers a
config reset.

The button also serves as a **wake source** — pressing it wakes the ESP32 from deep sleep
(EXT0 wakeup on GPIO4 LOW).

---

## Firmware Architecture

All firmware lives in `firmware/watch_firmware/`. The main sketch `watch_firmware.ino`
includes a set of header modules (Arduino requires headers in the same folder as the `.ino`):

| File | Responsibility |
|------|----------------|
| **`watch_firmware.ino`** | Entry point. Handles wake reason, button-press classification, dispatches to the right action, then deep-sleeps. |
| **`config.h`** | All constants: Supabase URL/key, food API URL, pin numbers, I2C addresses, button timings, sleep duration. **No secrets** (WiFi/UUID live in flash). |
| **`sensors.h`** | Initializes & reads all three sensors. `readSensors()` does the 8-second HR/SpO2 capture; `updateStepCount()` / `resetStepCount()` handle steps. |
| **`wifi_handler.h`** | `wifiConnect()`, `uploadHealthMetrics()` → Supabase REST, `uploadFoodScan()` → Supabase REST. NaN-safe JSON (skips invalid fields). |
| **`provisioning.h`** | First-boot WiFi access point + web form to enter WiFi credentials and user UUID; saves to NVS flash. |

Standalone test sketches (run before flashing the main firmware):

| File | Purpose |
|------|---------|
| `firmware/test_sensors/test_sensors.ino` | Verify all three sensors respond on the I2C bus |
| `firmware/test_button/test_button.ino` | Verify the button + all four press types |

> **Note:** the headers in `firmware/` (root) are older copies. The **active, maintained**
> firmware is in `firmware/watch_firmware/`.

---

## How a Reading Works (end-to-end flow)

```
   ┌─ Deep sleep ──────────────────────────────────────────────────────┐
   │                                                                    │
   │   Wake source:  ⏱ 5-min timer    OR    🔘 button press (GPIO4)     │
   │                          │                                         │
   └──────────────────────────┼─────────────────────────────────────────┘
                              ▼
              Classify press (short / long / very-long / double)
                              │
            ┌─────────────────┼──────────────────┬─────────────────┐
         SHORT             LONG              VERY-LONG          DOUBLE
            │                 │                   │                 │
       Read sensors      Reset steps        Pulse GPIO16       Clear config
            │             (then sleep)      → ESP32-CAM         → reboot
            ▼                                  (then sleep)      to setup
   ┌────────────────────┐
   │ 1. Body temp (MLX)  │
   │ 2. Accel/gyro (MPU) │
   │ 3. HR + SpO2        │  ← 2 × 4s passes, averaged (MAX30102 + Maxim algo)
   │ 4. Step count (MPU) │
   └─────────┬──────────┘
             ▼
     Connect WiFi (2.4 GHz)
             │
             ▼
   POST → Supabase /rest/v1/health_metrics   (source = 'watch')
             │  HTTP 201
             ▼
   ┌─────────────────────────────────────────────────────┐
   │  Supabase Realtime broadcasts the new row instantly  │
   ├──────────────────────────┬──────────────────────────┤
   ▼                          ▼                          
  Flutter app (gp_pro)    Next.js dashboard               
  live vitals update      (watch_dashboard)               
             │
             ▼
       Back to deep sleep
```

The watch authenticates to Supabase using the **anon key** directly (no login session).
Row-Level-Security policies allow an anonymous insert as long as the `user_id` matches a
real `auth.users` row.

---

## Database Schema

Full schema with RLS policies is in **`supabase_schema.sql`**. Three tables:

### `health_metrics`
The central table. Written by **both** the watch (automatic) and the Flutter app (manual).

| Column | Type | Written by | Meaning |
|--------|------|-----------|---------|
| `id` | uuid | auto | Primary key |
| `user_id` | uuid | both | FK → `auth.users` |
| `heart_rate` | float | **watch** | bpm (MAX30102) |
| `spo2` | float | **watch** | blood oxygen % (MAX30102) |
| `temperature` | float | **watch** | body temp °C (MLX90614) |
| `ambient_temp` | float | **watch** | air temp °C (MLX90614) |
| `accel_x/y/z` | float | **watch** | acceleration g (MPU-9250) |
| `steps` | integer | **watch** | step count this session |
| `blood_pressure_sys/dia` | integer | app | mmHg (manual) |
| `blood_sugar` | integer | app | mg/dL (manual) |
| `calories` | integer | app | kcal (manual) |
| `hydration` | float | app | liters (manual) |
| `sleep_hours` | integer | app | hours (manual) |
| `source` | text | both | `'watch'` or `'app'` |
| `created_at` | timestamptz | auto | row time |

### `daily_activity`
Written by the **Flutter app only** — daily nutrition goals and streaks
(calories, carbs, protein, fat, each with a goal + `streak_days`). One row per user per day.

### `food_scans`
Written by the **food_model API** (and the watch via that API). Stores food photo detection
results: `detections` (JSON array of `{label, calories, protein, carbs, fat}`), plus
`total_calories`, `protein_g`, `carbs_g`, `fat_g`. `image_path` points into the
`food-images` Storage bucket.

### Realtime
Live updates to the Flutter app and dashboard require enabling Realtime (run once in the
SQL editor):

```sql
alter publication supabase_realtime add table public.health_metrics;
alter publication supabase_realtime add table public.daily_activity;
```

---

## First-Time Setup (Provisioning)

WiFi credentials and the user UUID are **not** hardcoded — they're stored in the ESP32's
NVS flash after a one-time setup:

1. On first boot (or after a config reset), the watch creates a WiFi hotspot
   **`Watch-Setup`** (password: `watchsetup`).
2. Connect your phone/laptop to that hotspot and open **`http://192.168.4.1`**.
3. Enter your **WiFi SSID + password** (⚠️ must be a **2.4 GHz** network — ESP32 can't do 5 GHz)
   and your **Supabase user UUID**.
4. The watch saves them to flash and restarts into normal operation.

To re-provision: **double-press** the button, or hold it during power-on for 5 seconds.

---

## Building & Flashing

**Arduino IDE settings:**

| Setting | Value |
|---------|-------|
| Board | `ESP32 Dev Module` |
| Partition Scheme | `Huge APP (3MB No OTA)` — **required** |
| Upload Speed | `115200` — higher speeds fail on this board's CH340 chip |
| Flash Mode | `DIO` |
| Port | e.g. `/dev/cu.usbserial-599D0150011` |

**Steps:**
1. Open `firmware/watch_firmware/watch_firmware.ino` in the Arduino IDE.
2. Select the settings above.
3. Click **Upload**. When the console shows `Connecting......`, **hold the BOOT button**
   on the ESP32 until it starts flashing.
4. Open the **Serial Monitor** at `115200` baud to watch the logs.

---

## Required Libraries

Install via Arduino Library Manager:

- **MPU9250_asukiaaa** by asukiaaa
- **Adafruit MLX90614** by Adafruit
- **SparkFun MAX3010x Pulse and Proximity Sensor Library** by SparkFun
  (also provides `spo2_algorithm.h`, used for HR/SpO2)
- **ArduinoJson** v6.x by Benoit Blanchon

These come bundled with the ESP32 Arduino core (no install needed):
`WiFi.h`, `HTTPClient.h`, `Wire.h`, `Preferences.h`, `WebServer.h`, `esp_camera.h`.

---

## Troubleshooting

| Symptom | Cause / Fix |
|---------|-------------|
| `MLX90614 not found` / temp = NaN | Cold I2C bus — MPU is read first to warm it; also ensure MLX is on **3.3V** and clock is reset to 100 kHz after MAX30102 init (which forces 400 kHz). |
| `HR=-1 / SpO2=-1` even with finger on | LED amplitude too low, or finger moved. LEDs are driven at `0x24`; hold finger **still** for the full 8 s. |
| HR reads too high / jittery | Short window jitter — firmware uses 2 averaged 4 s passes. Increase `NUM_PASSES` in `sensors.h` for more stability. |
| `WiFi Failed — status=6` | You entered a **5 GHz** network. ESP32 only supports **2.4 GHz**. |
| `POST → 400, column not found` | DB schema out of date — re-run `supabase_schema.sql` and reload the schema cache. |
| `POST → 401/403, permission denied` | RLS policy issue — ensure the anon-insert policies from `supabase_schema.sql` exist. |
| Clang errors in editor (`Wire.h not found`, `Unknown type 'byte'`) | **False positives** from the editor's C++ analyzer — Arduino IDE compiles fine. Ignore them. |
| Upload fails / `Connecting......` hangs | Hold the **BOOT** button during upload; ensure speed is `115200` and flash mode `DIO`. |
