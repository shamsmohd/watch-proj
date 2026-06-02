#pragma once
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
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
