#pragma once

// ─── Supabase (only non-sensitive constants stay here) ───────────────────────
// WiFi SSID/password and user UUID are stored in NVS flash after provisioning.
// See provisioning.h — on first boot the watch creates "Watch-Setup" hotspot.
#define SUPABASE_URL      "https://your-project.supabase.co"
#define SUPABASE_ANON_KEY "your-anon-key-here"

// ─── Food Model API (your deployed server) ───────────────────────────────────
#define FOOD_API_URL     "https://ai-api-9005.onrender.com/predict"

// ─── I2C pins (custom, avoids camera GPIO21/22 conflict) ─────────────────────
#define I2C_SDA  13
#define I2C_SCL  15

// ─── Touch sensor ─────────────────────────────────────────────────────────────
#define TOUCH_PIN        12
#define SHORT_PRESS_MS   50
#define LONG_PRESS_MS    1000

// ─── Status LED ───────────────────────────────────────────────────────────────
#define LED_PIN          2   // built-in LED on most ESP32 DevKit V1 boards

// ─── Deep sleep ───────────────────────────────────────────────────────────────
#define SLEEP_DURATION_US  (300ULL * 1000000ULL)  // 5 minutes

// ─── Camera pins (OV3660 / AI-Thinker layout) ────────────────────────────────
// These are the standard ESP32-CAM pins; OV3660 uses the same DVP bus as OV2640
#define CAM_PIN_PWDN    32
#define CAM_PIN_RESET   -1   // tied HIGH on most modules
#define CAM_PIN_XCLK     0   // BOOT pin dual-use — safe after boot
#define CAM_PIN_SIOD    26   // camera's own I2C SDA (separate from sensor bus)
#define CAM_PIN_SIOC    27   // camera's own I2C SCL
#define CAM_PIN_D7      35
#define CAM_PIN_D6      34
#define CAM_PIN_D5      39
#define CAM_PIN_D4      36
#define CAM_PIN_D3      21
#define CAM_PIN_D2      19
#define CAM_PIN_D1      18
#define CAM_PIN_D0       5
#define CAM_PIN_VSYNC   25
#define CAM_PIN_HREF    23
#define CAM_PIN_PCLK    22

// ─── Sensor I2C addresses ─────────────────────────────────────────────────────
#define MPU9250_ADDR    0x68   // AD0 pin → GND
#define MLX90614_ADDR   0x5A   // fixed
#define MAX30102_ADDR   0x57   // fixed
