#pragma once
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include "config.h"

// ─── NVS namespace ────────────────────────────────────────────────────────────
#define NVS_NAMESPACE  "watch"
#define NVS_KEY_SSID   "wifi_ssid"
#define NVS_KEY_PASS   "wifi_pass"
#define NVS_KEY_UUID   "user_uuid"

static Preferences prefs;

// ─── Load credentials from NVS ───────────────────────────────────────────────
struct WatchConfig {
    String wifiSSID;
    String wifiPass;
    String userUUID;
    bool   isComplete;
};

WatchConfig loadConfig() {
    prefs.begin(NVS_NAMESPACE, true);  // read-only
    WatchConfig cfg;
    cfg.wifiSSID  = prefs.getString(NVS_KEY_SSID, "");
    cfg.wifiPass  = prefs.getString(NVS_KEY_PASS, "");
    cfg.userUUID  = prefs.getString(NVS_KEY_UUID,  "");
    prefs.end();
    cfg.isComplete = cfg.wifiSSID.length() > 0 && cfg.userUUID.length() > 0;
    return cfg;
}

void saveConfig(const String &ssid, const String &pass, const String &uuid) {
    prefs.begin(NVS_NAMESPACE, false);  // read-write
    prefs.putString(NVS_KEY_SSID, ssid);
    prefs.putString(NVS_KEY_PASS, pass);
    prefs.putString(NVS_KEY_UUID,  uuid);
    prefs.end();
}

void clearConfig() {
    prefs.begin(NVS_NAMESPACE, false);
    prefs.clear();
    prefs.end();
}

// ─── Provisioning web server ──────────────────────────────────────────────────
static WebServer server(80);
static bool      provisioningDone = false;

static const char HTML_FORM[] PROGMEM = R"rawhtml(
<!DOCTYPE html>
<html lang="en">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1.0">
  <title>Watch Setup</title>
  <style>
    * { box-sizing: border-box; margin: 0; padding: 0; }
    body {
      font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", sans-serif;
      background: #0f172a; color: #e2e8f0;
      display: flex; justify-content: center; align-items: center;
      min-height: 100vh; padding: 16px;
    }
    .card {
      background: #1e293b; border-radius: 16px; padding: 32px;
      width: 100%; max-width: 420px;
      box-shadow: 0 25px 50px rgba(0,0,0,0.5);
    }
    .logo { font-size: 40px; text-align: center; margin-bottom: 8px; }
    h1 { text-align: center; font-size: 22px; color: #f1f5f9; margin-bottom: 4px; }
    p.sub { text-align: center; font-size: 13px; color: #94a3b8; margin-bottom: 28px; }
    label { display: block; font-size: 13px; color: #94a3b8; margin-bottom: 6px; }
    input {
      width: 100%; padding: 12px 14px; border-radius: 10px;
      border: 1px solid #334155; background: #0f172a; color: #f1f5f9;
      font-size: 14px; margin-bottom: 18px; outline: none;
    }
    input:focus { border-color: #6366f1; }
    .hint {
      font-size: 12px; color: #64748b; margin-top: -14px;
      margin-bottom: 18px; line-height: 1.4;
    }
    button {
      width: 100%; padding: 14px; border-radius: 10px; border: none;
      background: #6366f1; color: white; font-size: 15px;
      font-weight: 600; cursor: pointer; transition: background 0.2s;
    }
    button:hover { background: #4f46e5; }
    .divider { border-top: 1px solid #334155; margin: 24px 0; }
  </style>
</head>
<body>
  <div class="card">
    <div class="logo">⌚</div>
    <h1>Watch Setup</h1>
    <p class="sub">Connect your health watch to WiFi and your account</p>
    <form method="POST" action="/save">
      <div class="divider"></div>

      <label>WiFi Network (SSID)</label>
      <input type="text" name="ssid" placeholder="Your WiFi name" required>

      <label>WiFi Password</label>
      <input type="password" name="pass" placeholder="Your WiFi password">

      <div class="divider"></div>

      <label>Your User UUID</label>
      <input type="text" name="uuid"
             placeholder="xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx"
             pattern="[0-9a-fA-F\-]{36}" required>
      <p class="hint">
        Find this in the health app → Profile → tap your name → copy the UUID shown.
      </p>

      <button type="submit">Save &amp; Connect</button>
    </form>
  </div>
</body>
</html>
)rawhtml";

static const char HTML_SUCCESS[] PROGMEM = R"rawhtml(
<!DOCTYPE html>
<html lang="en">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1.0">
  <title>Watch Setup — Done</title>
  <style>
    * { box-sizing: border-box; margin: 0; padding: 0; }
    body {
      font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", sans-serif;
      background: #0f172a; color: #e2e8f0;
      display: flex; justify-content: center; align-items: center;
      min-height: 100vh;
    }
    .card {
      background: #1e293b; border-radius: 16px; padding: 40px 32px;
      width: 100%; max-width: 420px; text-align: center;
      box-shadow: 0 25px 50px rgba(0,0,0,0.5);
    }
    .icon { font-size: 64px; margin-bottom: 16px; }
    h1 { font-size: 22px; color: #f1f5f9; margin-bottom: 8px; }
    p { color: #94a3b8; font-size: 14px; line-height: 1.6; }
    .highlight { color: #6366f1; font-weight: 600; }
  </style>
</head>
<body>
  <div class="card">
    <div class="icon">✅</div>
    <h1>All set!</h1>
    <p>
      Configuration saved.<br>
      The watch is <span class="highlight">restarting</span> and will connect
      to your WiFi in a few seconds.<br><br>
      You can reconnect to your normal WiFi now.
    </p>
  </div>
</body>
</html>
)rawhtml";

void handleRoot()  { server.send_P(200, "text/html", HTML_FORM); }
void handleNotFound() { server.sendHeader("Location", "/"); server.send(302); }

void handleSave() {
    String ssid = server.arg("ssid");
    String pass = server.arg("pass");
    String uuid = server.arg("uuid");

    // Trim whitespace that mobile keyboards sometimes add
    ssid.trim(); pass.trim(); uuid.trim();

    if (ssid.length() == 0 || uuid.length() == 0) {
        server.send(400, "text/plain", "SSID and UUID are required");
        return;
    }

    saveConfig(ssid, pass, uuid);
    server.send_P(200, "text/html", HTML_SUCCESS);

    Serial.printf("[PROV] Saved SSID=%s UUID=%s\n", ssid.c_str(), uuid.c_str());
    provisioningDone = true;
}

// ─── Run provisioning AP until user submits the form ─────────────────────────
// Returns the saved config after restart (call this only when config is missing)
void runProvisioningPortal() {
    Serial.println("[PROV] Starting provisioning AP: Watch-Setup");

    WiFi.mode(WIFI_AP);
    WiFi.softAP("Watch-Setup", "watchsetup");
    delay(500);

    IPAddress ip = WiFi.softAPIP();
    Serial.printf("[PROV] Portal at http://%s\n", ip.toString().c_str());

    // Blink rapidly while in provisioning mode
    pinMode(LED_PIN, OUTPUT);

    server.on("/",      HTTP_GET,  handleRoot);
    server.on("/save",  HTTP_POST, handleSave);
    server.onNotFound(handleNotFound);
    server.begin();

    unsigned long lastBlink = 0;
    bool ledState = false;

    while (!provisioningDone) {
        server.handleClient();
        // Rapid blink during provisioning
        if (millis() - lastBlink > 250) {
            lastBlink = millis();
            ledState = !ledState;
            digitalWrite(LED_PIN, ledState);
        }
    }

    server.stop();
    WiFi.softAPdisconnect(true);
    digitalWrite(LED_PIN, LOW);
    delay(500);

    Serial.println("[PROV] Done — restarting...");
    ESP.restart();
}
