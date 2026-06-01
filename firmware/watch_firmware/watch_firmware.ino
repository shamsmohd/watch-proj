/*
 * Graduation Project — Smart Health Watch Firmware
 * ESP32 DevKit V1 + MPU-9250 + GY-906 + MAX30102 + TTP-223B + OV3660
 *
 * First boot:
 *   1. Watch creates WiFi hotspot "Watch-Setup" (password: watchsetup)
 *   2. Connect your phone → open http://192.168.4.1
 *   3. Enter your WiFi credentials + your Supabase user UUID
 *   4. Watch restarts and operates normally from then on
 *
 * Normal operation:
 *   Short press  → read sensors + upload to Supabase health_metrics
 *   Long press   → capture food photo + call food_model API + store in food_scans
 *   Auto timer   → deep sleep 5 min, then auto health reading on wake
 *
 * Reset config: hold touch sensor for 10 s at startup (LED fast-blinks)
 *
 * Required libraries (Arduino Library Manager):
 *   MPU9250_asukiaaa  |  Adafruit MLX90614  |  SparkFun MAX3010x  |  ArduinoJson
 *
 * Board: "ESP32 Dev Module"
 * Partition: "Huge APP (3MB No OTA)"
 */

#include <Wire.h>
#include "config.h"
#include "provisioning.h"
#include "sensors.h"
#include "camera_module.h"
#include "wifi_handler.h"

// ─── Deep-sleep persistent state ─────────────────────────────────────────────
RTC_DATA_ATTR int bootCount = 0;

// ─── Custom I2C bus for sensors (avoids camera GPIO21/22 conflict) ──────────
TwoWire sensorWire = TwoWire(1);

// ─── Runtime config (loaded from NVS) ────────────────────────────────────────
static WatchConfig cfg;

// ─── Wake reason ─────────────────────────────────────────────────────────────
enum WakeReason { WAKE_TIMER, WAKE_TOUCH, WAKE_RESET };

WakeReason getWakeReason() {
    switch (esp_sleep_get_wakeup_cause()) {
        case ESP_SLEEP_WAKEUP_TIMER: return WAKE_TIMER;
        case ESP_SLEEP_WAKEUP_EXT0:  return WAKE_TOUCH;
        default:                     return WAKE_RESET;
    }
}

// ─── LED helpers ──────────────────────────────────────────────────────────────
void blink(int n, int ms = 100) {
    for (int i = 0; i < n; i++) {
        digitalWrite(LED_PIN, HIGH); delay(ms);
        digitalWrite(LED_PIN, LOW);  delay(ms);
    }
}

// ─── Detect touch press type ─────────────────────────────────────────────────
enum PressType { PRESS_NONE, PRESS_SHORT, PRESS_LONG };

PressType detectPress(unsigned long waitMs = 2000) {
    unsigned long start = millis();
    while (!digitalRead(TOUCH_PIN)) {
        if (millis() - start > waitMs) return PRESS_NONE;
        delay(10);
    }
    start = millis();
    while (digitalRead(TOUCH_PIN)) delay(10);
    unsigned long held = millis() - start;
    if (held >= LONG_PRESS_MS)  return PRESS_LONG;
    if (held >= SHORT_PRESS_MS) return PRESS_SHORT;
    return PRESS_NONE;
}

// ─── Config reset: hold touch for 10 s at power-on ───────────────────────────
void checkConfigReset() {
    if (!digitalRead(TOUCH_PIN)) return;
    Serial.println("[MAIN] Touch held — config reset in 10 s...");
    unsigned long start = millis();
    while (digitalRead(TOUCH_PIN)) {
        if (millis() - start > 10000) {
            clearConfig();
            Serial.println("[MAIN] Config cleared — restarting for provisioning");
            blink(10, 50);
            ESP.restart();
        }
        // Blink fast while waiting
        digitalWrite(LED_PIN, (millis() / 200) % 2);
        delay(10);
    }
    digitalWrite(LED_PIN, LOW);
}

// ─── Health reading + upload ──────────────────────────────────────────────────
void doHealthReading() {
    Serial.println("[MAIN] Health reading...");
    blink(1, 200);

    SensorData data = readSensors();
    data.steps = updateStepCount();

    Serial.printf("[MAIN] HR=%.0f bpm  SpO2=%.1f%%  Temp=%.1fC  Steps=%d\n",
        data.heartRate, data.spO2, data.bodyTempC, data.steps);

    if (wifiConnect(cfg.wifiSSID, cfg.wifiPass)) {
        bool ok = uploadHealthMetrics(data, cfg.userUUID);
        blink(ok ? 3 : 5, 100);
        WiFi.disconnect(true);
    } else {
        blink(5, 50);
    }
}

// ─── Food scan ────────────────────────────────────────────────────────────────
void doFoodScan() {
    Serial.println("[MAIN] Food scan...");
    blink(2, 200);

    camera_fb_t *fb = captureFrame();
    if (!fb) { blink(5, 50); return; }

    if (wifiConnect(cfg.wifiSSID, cfg.wifiPass)) {
        String result = uploadFoodImage(fb);
        esp_camera_fb_return(fb);
        fb = nullptr;

        if (!result.isEmpty()) {
            uploadFoodScan(result, cfg.userUUID);
            blink(3, 200);
        } else {
            blink(5, 50);
        }
        WiFi.disconnect(true);
    } else {
        esp_camera_fb_return(fb);
        blink(5, 50);
    }
}

// ─── setup ────────────────────────────────────────────────────────────────────
void setup() {
    Serial.begin(115200);
    bootCount++;
    Serial.printf("\n[MAIN] Boot #%d\n", bootCount);

    pinMode(LED_PIN,   OUTPUT);
    pinMode(TOUCH_PIN, INPUT);
    digitalWrite(LED_PIN, LOW);

    // Check for config reset gesture (hold touch at power-on)
    checkConfigReset();

    // Load config from NVS
    cfg = loadConfig();

    if (!cfg.isComplete) {
        // First boot or after reset — run the provisioning portal
        runProvisioningPortal();  // blocks until done, then ESP.restart()
        return;
    }

    Serial.printf("[MAIN] Config OK — user: %s\n", cfg.userUUID.c_str());

    // Start sensors on custom I2C bus
    sensorWire.begin(I2C_SDA, I2C_SCL, 400000);

    WakeReason reason = getWakeReason();
    Serial.printf("[MAIN] Wake: %s\n",
        reason == WAKE_TIMER ? "timer" :
        reason == WAKE_TOUCH ? "touch" : "reset");

    if (reason == WAKE_TOUCH) {
        PressType press = detectPress(3000);
        if (press == PRESS_LONG) {
            if (!sensorsInit(sensorWire)) Serial.println("[MAIN] Some sensors missing");
            if (cameraInit()) doFoodScan();
            else blink(5, 50);
        } else {
            if (!sensorsInit(sensorWire)) Serial.println("[MAIN] Some sensors missing");
            doHealthReading();
        }
    } else {
        // Timer wake or first normal boot
        if (!sensorsInit(sensorWire)) Serial.println("[MAIN] Some sensors missing");
        doHealthReading();
    }

    // Sleep until next reading
    Serial.println("[MAIN] Sleeping...");
    digitalWrite(LED_PIN, LOW);
    esp_sleep_enable_timer_wakeup(SLEEP_DURATION_US);
    esp_sleep_enable_ext0_wakeup((gpio_num_t)TOUCH_PIN, HIGH);
    delay(100);
    esp_deep_sleep_start();
}

void loop() {}
