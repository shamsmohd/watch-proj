#pragma once

// ─── Supabase (only non-sensitive constants stay here) ───────────────────────
// WiFi SSID/password and user UUID are stored in NVS flash after provisioning.
// See provisioning.h — on first boot the watch creates "Watch-Setup" hotspot.
#define SUPABASE_URL      "https://gmdosbaezuykmyuiidhk.supabase.co"
#define SUPABASE_ANON_KEY "eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9.eyJpc3MiOiJzdXBhYmFzZSIsInJlZiI6ImdtZG9zYmFlenV5a215dWlpZGhrIiwicm9sZSI6ImFub24iLCJpYXQiOjE3NzMxNzg5NjYsImV4cCI6MjA4ODc1NDk2Nn0.w1_wDYwuOSoX3QpaDjryGdV86j2qrNKJrAxMSKLM-a0"

// ─── Food Model API (your deployed server) ───────────────────────────────────
#define FOOD_API_URL     "https://ai-api-9005.onrender.com/predict"

// ─── I2C pins (custom, avoids camera GPIO21/22 conflict) ─────────────────────
#define I2C_SDA  13
#define I2C_SCL  15

// ─── Push button (INPUT_PULLUP — LOW = pressed, one leg to GPIO4, other to GND)
#define BTN_PIN              4
#define BTN_DEBOUNCE_MS     30    // ignore presses shorter than this
#define BTN_LONG_MS        800    // hold ≥ 800 ms → long press (step reset)
#define BTN_VERY_LONG_MS  3000    // hold ≥ 3 s   → very long press (camera)
#define BTN_DOUBLE_GAP_MS  400    // max gap between two short presses for double

// ─── Camera trigger wire (DevKit V1 GPIO14 → ESP32-CAM GPIO13) ───────────────
#define CAM_TRIGGER_PIN     14    // pull HIGH 500 ms to signal ESP32-CAM

// ─── Status LED ───────────────────────────────────────────────────────────────
#define LED_PIN          2   // built-in LED on most ESP32 DevKit V1 boards

// ─── Deep sleep ───────────────────────────────────────────────────────────────
#define SLEEP_DURATION_US  (300ULL * 1000000ULL)  // 5 minutes

// ─── Sensor I2C addresses ─────────────────────────────────────────────────────
#define MPU9250_ADDR    0x68   // AD0 pin → GND
#define MLX_I2C_ADDR    0x5A   // MLX90614 bus address (renamed — Adafruit lib defines MLX90614_ADDR as 0x2E internally)
#define MAX30102_ADDR   0x57   // fixed
