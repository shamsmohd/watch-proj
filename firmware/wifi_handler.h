#pragma once
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include "esp_camera.h"
#include "config.h"
#include "sensors.h"

// ─── WiFi (credentials passed in from NVS at runtime) ────────────────────────
bool wifiConnect(const String &ssid, const String &pass, int timeoutMs = 10000) {
    WiFi.begin(ssid.c_str(), pass.c_str());
    Serial.print("[WiFi] Connecting");
    unsigned long start = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - start < timeoutMs) {
        delay(500);
        Serial.print(".");
    }
    if (WiFi.status() == WL_CONNECTED) {
        Serial.printf("\n[WiFi] Connected: %s\n", WiFi.localIP().toString().c_str());
        return true;
    }
    Serial.println("\n[WiFi] Failed");
    return false;
}

// ─── POST health_metrics to Supabase ─────────────────────────────────────────
bool uploadHealthMetrics(const SensorData &d, const String &userUUID) {
    if (WiFi.status() != WL_CONNECTED) return false;

    StaticJsonDocument<512> doc;
    doc["user_id"]        = userUUID;
    doc["heart_rate"]     = (d.heartRate > 0) ? d.heartRate : (float)0;
    doc["spo2"]           = (d.spO2 > 0)      ? d.spO2      : (float)0;
    doc["temperature"]    = d.bodyTempC;
    doc["ambient_temp"]   = d.ambientTempC;
    doc["accel_x"]        = d.accelX;
    doc["accel_y"]        = d.accelY;
    doc["accel_z"]        = d.accelZ;
    doc["steps"]          = d.steps;
    doc["source"]         = "watch";

    String body;
    serializeJson(doc, body);

    HTTPClient http;
    String url = String(SUPABASE_URL) + "/rest/v1/health_metrics";
    http.begin(url);
    http.addHeader("Content-Type",  "application/json");
    http.addHeader("apikey",        SUPABASE_ANON_KEY);
    http.addHeader("Authorization", String("Bearer ") + SUPABASE_ANON_KEY);
    http.addHeader("Prefer",        "return=minimal");

    int code = http.POST(body);
    Serial.printf("[Supabase] POST health_metrics → %d\n", code);
    http.end();
    return (code == 201);
}

// ─── POST food image to your food_model API ───────────────────────────────────
String uploadFoodImage(camera_fb_t *fb) {
    if (!fb || WiFi.status() != WL_CONNECTED) return "";

    HTTPClient http;
    http.begin(FOOD_API_URL);
    http.setTimeout(30000);   // food model API can be slow (cold start on Render)

    // Multipart form-data — matches what scanner_screen.dart sends
    String boundary = "WatchBoundary123";
    String bodyHeader =
        "--" + boundary + "\r\n"
        "Content-Disposition: form-data; name=\"file\"; filename=\"food.jpg\"\r\n"
        "Content-Type: image/jpeg\r\n\r\n";
    String bodyFooter = "\r\n--" + boundary + "--\r\n";

    int totalLen = bodyHeader.length() + fb->len + bodyFooter.length();

    http.addHeader("Content-Type", "multipart/form-data; boundary=" + boundary);
    http.addHeader("Content-Length", String(totalLen));

    // Build payload in one buffer (QVGA JPEG is ~15–25 kB, safe without PSRAM)
    uint8_t *payload = (uint8_t*)malloc(totalLen);
    if (!payload) {
        Serial.println("[Food API] malloc failed");
        http.end();
        return "";
    }
    int pos = 0;
    memcpy(payload + pos, bodyHeader.c_str(), bodyHeader.length()); pos += bodyHeader.length();
    memcpy(payload + pos, fb->buf, fb->len);                        pos += fb->len;
    memcpy(payload + pos, bodyFooter.c_str(), bodyFooter.length());

    int code = http.POST(payload, totalLen);
    free(payload);

    String result = "";
    if (code == 200) {
        result = http.getString();
        Serial.printf("[Food API] Response: %s\n", result.c_str());
    } else {
        Serial.printf("[Food API] Failed: %d\n", code);
    }
    http.end();
    return result;
}

// ─── Optionally store food scan result in Supabase ────────────────────────────
bool uploadFoodScan(const String &apiResponse, const String &userUUID) {
    if (apiResponse.isEmpty() || WiFi.status() != WL_CONNECTED) return false;

    // Parse the food model JSON to extract totals
    DynamicJsonDocument parsed(2048);
    if (deserializeJson(parsed, apiResponse) != DeserializationError::Ok) return false;

    StaticJsonDocument<1024> doc;
    doc["user_id"]       = userUUID;
    doc["detections"]    = parsed["detections"];
    doc["total_calories"]= parsed["total_calories"] | 0;
    doc["protein_g"]     = parsed["total_protein"]  | 0;
    doc["carbs_g"]       = parsed["total_carbs"]    | 0;
    doc["fat_g"]         = parsed["total_fat"]      | 0;
    doc["source"]        = "watch";

    String body;
    serializeJson(doc, body);

    HTTPClient http;
    String url = String(SUPABASE_URL) + "/rest/v1/food_scans";
    http.begin(url);
    http.addHeader("Content-Type",  "application/json");
    http.addHeader("apikey",        SUPABASE_ANON_KEY);
    http.addHeader("Authorization", String("Bearer ") + SUPABASE_ANON_KEY);
    http.addHeader("Prefer",        "return=minimal");

    int code = http.POST(body);
    Serial.printf("[Supabase] POST food_scans → %d\n", code);
    http.end();
    return (code == 201);
}
