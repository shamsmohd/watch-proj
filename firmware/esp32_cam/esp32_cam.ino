/*
 * Graduation Project — Food Camera Firmware (ESP32-CAM, AI-Thinker)
 *
 * Pairs with the DevKit V1 watch. A "very long" button press on the watch
 * pulses DevKit GPIO16 → this board's TRIGGER_PIN (GPIO13). On that pulse the
 * camera:
 *   1. Flashes the LED + captures a JPEG of the food
 *   2. POSTs the image to the food_model API (/predict, multipart "image")
 *   3. Reads back { detections, totals } (calories / protein / carbs / fat)
 *   4. Inserts a row into Supabase `food_scans` (source = 'watch')
 *
 * First boot: creates WiFi AP "WatchCam-Setup" (password: watchsetup),
 * serves a setup page at http://192.168.4.1 — enter WiFi + the SAME user UUID
 * you used on the watch. To re-provision, erase flash and re-upload.
 *
 * Board:     "AI Thinker ESP32-CAM"
 * Partition: "Huge APP (3MB No OTA)"
 * PSRAM:     Enabled
 *
 * Required libraries: ArduinoJson v6.x (esp_camera / WiFi / HTTPClient ship
 * with the ESP32 core).
 */

#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include "esp_camera.h"
#include "config.h"
#include "provisioning.h"

static CamConfig cfg;

// ─── Camera init (AI-Thinker OV2640) ──────────────────────────────────────────
bool cameraInit() {
    camera_config_t c;
    c.ledc_channel = LEDC_CHANNEL_0;
    c.ledc_timer   = LEDC_TIMER_0;
    c.pin_d0       = CAM_PIN_D0;
    c.pin_d1       = CAM_PIN_D1;
    c.pin_d2       = CAM_PIN_D2;
    c.pin_d3       = CAM_PIN_D3;
    c.pin_d4       = CAM_PIN_D4;
    c.pin_d5       = CAM_PIN_D5;
    c.pin_d6       = CAM_PIN_D6;
    c.pin_d7       = CAM_PIN_D7;
    c.pin_xclk     = CAM_PIN_XCLK;
    c.pin_pclk     = CAM_PIN_PCLK;
    c.pin_vsync    = CAM_PIN_VSYNC;
    c.pin_href     = CAM_PIN_HREF;
    c.pin_sscb_sda = CAM_PIN_SIOD;
    c.pin_sscb_scl = CAM_PIN_SIOC;
    c.pin_pwdn     = CAM_PIN_PWDN;
    c.pin_reset    = CAM_PIN_RESET;
    c.xclk_freq_hz = 20000000;
    c.pixel_format = PIXFORMAT_JPEG;
    c.grab_mode    = CAMERA_GRAB_LATEST;
    c.fb_location  = CAMERA_FB_IN_PSRAM;

    if (psramFound()) {
        c.frame_size   = FRAMESIZE_SVGA;  // 800x600 — good detail for food
        c.jpeg_quality = 10;
        c.fb_count     = 2;
    } else {
        c.frame_size   = FRAMESIZE_QVGA;  // 320x240 fallback
        c.jpeg_quality = 12;
        c.fb_count     = 1;
    }

    esp_err_t err = esp_camera_init(&c);
    if (err != ESP_OK) {
        Serial.printf("[CAM] Init failed: 0x%x\n", err);
        return false;
    }
    Serial.println("[CAM] OV2640 OK");
    return true;
}

// ─── WiFi connect ──────────────────────────────────────────────────────────────
bool wifiConnect(int timeoutMs = 20000) {
    if (WiFi.status() == WL_CONNECTED) return true;
    Serial.printf("[WiFi] Connecting to '%s'", cfg.wifiSSID.c_str());
    WiFi.mode(WIFI_STA);
    WiFi.begin(cfg.wifiSSID.c_str(), cfg.wifiPass.c_str());

    unsigned long start = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - start < timeoutMs) {
        delay(500);
        Serial.print(".");
    }
    if (WiFi.status() == WL_CONNECTED) {
        Serial.printf("\n[WiFi] Connected: %s\n", WiFi.localIP().toString().c_str());
        return true;
    }
    Serial.printf("\n[WiFi] Failed — status=%d\n", WiFi.status());
    return false;
}

// ─── Insert result into Supabase food_scans ───────────────────────────────────
bool uploadFoodScan(const String &detectionsJson,
                    long calories, float protein, float carbs, float fat) {
    if (WiFi.status() != WL_CONNECTED) return false;

    // Build the row body by hand so we can embed the detections array verbatim.
    String body = "{";
    body += "\"user_id\":\""       + cfg.userUUID + "\",";
    body += "\"detections\":"      + (detectionsJson.length() ? detectionsJson : String("[]")) + ",";
    body += "\"total_calories\":"  + String(calories) + ",";
    body += "\"protein_g\":"       + String(protein, 1) + ",";
    body += "\"carbs_g\":"         + String(carbs, 1) + ",";
    body += "\"fat_g\":"           + String(fat, 1) + ",";
    body += "\"source\":\"watch\"}";

    HTTPClient http;
    String url = String(SUPABASE_URL) + "/rest/v1/food_scans";
    http.begin(url);
    http.addHeader("Content-Type",  "application/json");
    http.addHeader("apikey",        SUPABASE_ANON_KEY);
    http.addHeader("Authorization", String("Bearer ") + SUPABASE_ANON_KEY);
    http.addHeader("Prefer",        "return=minimal");

    int code = http.POST(body);
    Serial.printf("[Supabase] POST food_scans → %d\n", code);
    if (code != 201) Serial.printf("[Supabase] Error: %s\n", http.getString().c_str());
    http.end();
    return code == 201;
}

// ─── Capture a frame, POST to the food API, store the result ──────────────────
void captureAndScan() {
    Serial.println("[CAM] Trigger received — capturing...");

    // Flash on, let exposure settle, then flush stale frames before the keeper.
    digitalWrite(FLASH_LED, HIGH);
    delay(150);
    for (int i = 0; i < 2; i++) {              // discard frames captured pre-flash
        camera_fb_t *stale = esp_camera_fb_get();
        if (stale) esp_camera_fb_return(stale);
    }
    camera_fb_t *fb = esp_camera_fb_get();      // the frame we actually keep
    digitalWrite(FLASH_LED, LOW);

    if (!fb || fb->len == 0) {
        Serial.println("[CAM] Capture failed");
        if (fb) esp_camera_fb_return(fb);
        return;
    }
    Serial.printf("[CAM] Captured %u bytes\n", fb->len);

    if (!wifiConnect()) { esp_camera_fb_return(fb); return; }

    // ── Build multipart/form-data body: header + JPEG + footer ──────────────
    String boundary = "----esp32camFoodBoundary";
    String head = "--" + boundary + "\r\n"
                  "Content-Disposition: form-data; name=\"image\"; filename=\"food.jpg\"\r\n"
                  "Content-Type: image/jpeg\r\n\r\n";
    String tail = "\r\n--" + boundary + "--\r\n";

    size_t total = head.length() + fb->len + tail.length();
    uint8_t *buf = (uint8_t *)ps_malloc(total);
    if (!buf) {
        Serial.println("[CAM] Out of memory for upload buffer");
        esp_camera_fb_return(fb);
        return;
    }
    memcpy(buf, head.c_str(), head.length());
    memcpy(buf + head.length(), fb->buf, fb->len);
    memcpy(buf + head.length() + fb->len, tail.c_str(), tail.length());
    esp_camera_fb_return(fb);  // JPEG copied into buf; release the frame buffer

    // ── POST to the food_model API ──────────────────────────────────────────
    HTTPClient http;
    http.begin(FOOD_API_URL);
    http.addHeader("Content-Type", "multipart/form-data; boundary=" + boundary);
    http.setTimeout(60000);  // Render free tier can cold-start slowly
    Serial.println("[API] Uploading image to food model...");

    int code = http.POST(buf, total);
    free(buf);
    Serial.printf("[API] /predict → %d\n", code);

    if (code != 200) {
        Serial.printf("[API] Error: %s\n", http.getString().c_str());
        http.end();
        return;
    }

    String resp = http.getString();
    http.end();

    // ── Parse { detections:[...], totals:{calories,protein_g,carbs_g,fat_g} } ─
    DynamicJsonDocument doc(8192);
    if (deserializeJson(doc, resp) != DeserializationError::Ok) {
        Serial.println("[API] Failed to parse response JSON");
        return;
    }

    JsonObject totals = doc["totals"];
    long  calories = totals["calories"]  | 0;
    float protein  = totals["protein_g"] | 0.0f;
    float carbs    = totals["carbs_g"]   | 0.0f;
    float fat      = totals["fat_g"]     | 0.0f;

    String detectionsJson;
    serializeJson(doc["detections"], detectionsJson);

    Serial.printf("[API] %d item(s) — %ld kcal  P=%.0f C=%.0f F=%.0f\n",
        doc["detections"].size(), calories, protein, carbs, fat);

    // ── Store in Supabase ────────────────────────────────────────────────────
    uploadFoodScan(detectionsJson, calories, protein, carbs, fat);
}

// ─── setup ───────────────────────────────────────────────────────────────────
void setup() {
    Serial.begin(115200);
    delay(200);
    Serial.println("\n[CAM] Boot");

    pinMode(STATUS_LED, OUTPUT);  digitalWrite(STATUS_LED, HIGH);  // off (active LOW)
    pinMode(FLASH_LED,  OUTPUT);  digitalWrite(FLASH_LED,  LOW);
    pinMode(TRIGGER_PIN, INPUT_PULLDOWN);  // DevKit drives HIGH on trigger; idle LOW

    cfg = loadConfig();
    if (!cfg.isComplete) {
        runProvisioningPortal();  // blocks → ESP.restart()
        return;
    }
    Serial.printf("[CAM] Config OK — user: %s\n", cfg.userUUID.c_str());

    if (!cameraInit()) {
        Serial.println("[CAM] Halting — camera init failed");
        while (true) delay(1000);
    }

    wifiConnect();  // connect once; reconnect lazily on each scan if dropped
    Serial.println("[CAM] Ready — waiting for trigger on GPIO13");
}

// ─── loop: watch for a rising edge on the trigger pin ─────────────────────────
void loop() {
    static bool prev = false;
    bool now = digitalRead(TRIGGER_PIN) == HIGH;

    if (now && !prev) {        // rising edge = watch signalled a food scan
        digitalWrite(STATUS_LED, LOW);   // status on (active LOW)
        captureAndScan();
        digitalWrite(STATUS_LED, HIGH);  // status off
        delay(500);            // debounce the 500 ms trigger pulse
    }
    prev = now;
    delay(20);
}
