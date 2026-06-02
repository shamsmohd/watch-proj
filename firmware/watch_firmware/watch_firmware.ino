/*
 * Graduation Project — Smart Health Watch Firmware
 * ESP32 DevKit V1 + MPU-9250 + GY-906 + MAX30102 + Push Button
 *
 * First boot:
 *   1. Watch creates WiFi hotspot "Watch-Setup" (password: watchsetup)
 *   2. Connect your phone → open http://192.168.4.1
 *   3. Enter your WiFi credentials + your Supabase user UUID
 *   4. Watch restarts and operates normally from then on
 *
 * Button actions (GPIO4, one leg to GND):
 *   Short press  (<800 ms)     → health reading + upload to Supabase
 *   Long press   (0.8 s – 3 s) → reset step counter
 *   Very long    (> 3 s)       → signal ESP32-CAM to take a food photo
 *   Double press               → config reset (clears WiFi + UUID from NVS)
 *
 * Auto timer wake: deep sleep 5 min → auto health reading
 *
 * Reset config via boot: hold button at power-on for 5 s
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
#include "wifi_handler.h"

// ─── Deep-sleep persistent state ─────────────────────────────────────────────
RTC_DATA_ATTR int bootCount = 0;

// ─── Custom I2C bus for sensors ───────────────────────────────────────────────
TwoWire sensorWire = TwoWire(1);

// ─── Runtime config (loaded from NVS) ────────────────────────────────────────
static WatchConfig cfg;

// ─── Wake reason ──────────────────────────────────────────────────────────────
enum WakeReason { WAKE_TIMER, WAKE_BTN, WAKE_RESET };

WakeReason getWakeReason() {
    switch (esp_sleep_get_wakeup_cause()) {
        case ESP_SLEEP_WAKEUP_TIMER: return WAKE_TIMER;
        case ESP_SLEEP_WAKEUP_EXT0:  return WAKE_BTN;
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

// ─── Button press classifier ──────────────────────────────────────────────────
// INPUT_PULLUP: not pressed = HIGH, pressed = LOW
enum PressType { PRESS_NONE, PRESS_SHORT, PRESS_LONG, PRESS_VERY_LONG, PRESS_DOUBLE };

PressType detectPress(unsigned long waitMs = 2000) {
    // Wait for button to be pressed
    unsigned long waitStart = millis();
    while (digitalRead(BTN_PIN) == HIGH) {
        if (millis() - waitStart > waitMs) return PRESS_NONE;
        delay(10);
    }

    delay(BTN_DEBOUNCE_MS);
    if (digitalRead(BTN_PIN) == HIGH) return PRESS_NONE;  // spurious

    // Measure how long button stays pressed
    unsigned long pressStart = millis();
    while (digitalRead(BTN_PIN) == LOW) delay(10);
    unsigned long held = millis() - pressStart;

    if (held < BTN_DEBOUNCE_MS)    return PRESS_NONE;
    if (held >= BTN_VERY_LONG_MS)  return PRESS_VERY_LONG;
    if (held >= BTN_LONG_MS)       return PRESS_LONG;

    // Short press — listen for a second press within BTN_DOUBLE_GAP_MS
    delay(BTN_DEBOUNCE_MS);
    unsigned long gapStart = millis();
    while (millis() - gapStart < BTN_DOUBLE_GAP_MS) {
        if (digitalRead(BTN_PIN) == LOW) {
            while (digitalRead(BTN_PIN) == LOW) delay(10);  // wait for release
            return PRESS_DOUBLE;
        }
        delay(10);
    }
    return PRESS_SHORT;
}

// ─── Config reset at boot: hold button for 5 s ───────────────────────────────
void checkConfigReset() {
    if (digitalRead(BTN_PIN) == HIGH) return;  // not pressed
    Serial.println("[MAIN] Button held at boot — config reset in 5 s...");
    unsigned long start = millis();
    while (digitalRead(BTN_PIN) == LOW) {
        if (millis() - start > 5000) {
            clearConfig();
            Serial.println("[MAIN] Config cleared — restarting for provisioning");
            blink(10, 50);
            ESP.restart();
        }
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

// ─── Step count reset ─────────────────────────────────────────────────────────
void doStepReset() {
    resetStepCount();
    Serial.println("[MAIN] Step count reset");
    blink(4, 80);  // 4 quick blinks = step reset confirmation
}

// ─── Signal ESP32-CAM to take a food photo ───────────────────────────────────
// Wire: DevKit V1 GPIO16 → ESP32-CAM GPIO13
void doCameraSignal() {
    Serial.println("[MAIN] Signalling ESP32-CAM...");
    digitalWrite(CAM_TRIGGER_PIN, HIGH);
    delay(500);
    digitalWrite(CAM_TRIGGER_PIN, LOW);
    blink(2, 300);  // 2 slow blinks = camera triggered
}

// ─── setup ────────────────────────────────────────────────────────────────────
void setup() {
    Serial.begin(115200);
    bootCount++;
    Serial.printf("\n[MAIN] Boot #%d\n", bootCount);

    pinMode(LED_PIN,         OUTPUT);
    pinMode(BTN_PIN,         INPUT_PULLUP);
    pinMode(CAM_TRIGGER_PIN, OUTPUT);
    digitalWrite(LED_PIN,         LOW);
    digitalWrite(CAM_TRIGGER_PIN, LOW);

    // Check for config reset gesture (hold button at power-on)
    checkConfigReset();

    // Load config from NVS
    cfg = loadConfig();

    if (!cfg.isComplete) {
        runProvisioningPortal();  // blocks until done, then ESP.restart()
        return;
    }

    Serial.printf("[MAIN] Config OK — user: %s\n", cfg.userUUID.c_str());

    WakeReason reason = getWakeReason();
    Serial.printf("[MAIN] Wake: %s\n",
        reason == WAKE_TIMER ? "timer" :
        reason == WAKE_BTN   ? "button" : "reset/power-on");

    // Detect press BEFORE sensor init — boot takes ~500ms so button may still be held
    PressType press = PRESS_NONE;
    if (reason == WAKE_BTN) {
        press = detectPress(2000);
        Serial.printf("[MAIN] Press type: %d\n", press);
        // Default to short press if button was released before we could measure
        if (press == PRESS_NONE) press = PRESS_SHORT;
    }

    sensorWire.begin(I2C_SDA, I2C_SCL, 100000);
    delay(500);  // let I2C bus settle before sensor init

    if (reason == WAKE_BTN) {
        switch (press) {
            case PRESS_SHORT:
                if (!sensorsInit(sensorWire)) Serial.println("[MAIN] Some sensors missing");
                doHealthReading();
                break;

            case PRESS_LONG:
                doStepReset();
                break;

            case PRESS_VERY_LONG:
                doCameraSignal();
                break;

            case PRESS_DOUBLE:
                Serial.println("[MAIN] Double press — clearing config");
                blink(10, 50);
                clearConfig();
                ESP.restart();
                break;

            default:
                break;
        }
    } else {
        // Timer wake or first normal boot → auto health reading
        if (!sensorsInit(sensorWire)) Serial.println("[MAIN] Some sensors missing");
        doHealthReading();
    }

    // Sleep until next reading
    Serial.println("[MAIN] Sleeping...");
    digitalWrite(LED_PIN, LOW);
    esp_sleep_enable_timer_wakeup(SLEEP_DURATION_US);
    esp_sleep_enable_ext0_wakeup((gpio_num_t)BTN_PIN, LOW);  // LOW = button pressed
    delay(100);
    esp_deep_sleep_start();
}

void loop() {}
