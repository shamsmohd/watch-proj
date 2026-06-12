/*
 * ESP32-CAM quick test — AI-Thinker OV2640
 *
 * What it checks:
 *   1. Camera init (OV2640)
 *   2. PSRAM detected
 *   3. Captures one frame, prints its size
 *   4. Serves a live JPEG stream at http://<board-ip>/
 *      Open that URL in a browser to see the camera feed.
 *
 * Board:  "AI Thinker ESP32-CAM"
 * PSRAM:  Enabled
 *
 * Set WIFI_SSID and WIFI_PASS below before uploading.
 */

#include <WiFi.h>
#include <WebServer.h>
#include "esp_camera.h"

// ── Set your WiFi credentials here ──────────────────────────────────────────
#define WIFI_SSID  "YOUR_WIFI_SSID"
#define WIFI_PASS  "YOUR_WIFI_PASS"

// ── AI-Thinker pin map ───────────────────────────────────────────────────────
#define CAM_PIN_PWDN    32
#define CAM_PIN_RESET   -1
#define CAM_PIN_XCLK     0
#define CAM_PIN_SIOD    26
#define CAM_PIN_SIOC    27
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

#define FLASH_LED  4   // white LED next to lens

WebServer server(80);

bool initCamera() {
  camera_config_t c;
  c.ledc_channel = LEDC_CHANNEL_0;
  c.ledc_timer   = LEDC_TIMER_0;
  c.pin_d0 = CAM_PIN_D0; c.pin_d1 = CAM_PIN_D1;
  c.pin_d2 = CAM_PIN_D2; c.pin_d3 = CAM_PIN_D3;
  c.pin_d4 = CAM_PIN_D4; c.pin_d5 = CAM_PIN_D5;
  c.pin_d6 = CAM_PIN_D6; c.pin_d7 = CAM_PIN_D7;
  c.pin_xclk  = CAM_PIN_XCLK;  c.pin_pclk  = CAM_PIN_PCLK;
  c.pin_vsync = CAM_PIN_VSYNC;  c.pin_href  = CAM_PIN_HREF;
  c.pin_sscb_sda = CAM_PIN_SIOD; c.pin_sscb_scl = CAM_PIN_SIOC;
  c.pin_pwdn  = CAM_PIN_PWDN;   c.pin_reset = CAM_PIN_RESET;
  c.xclk_freq_hz = 20000000;
  c.pixel_format = PIXFORMAT_JPEG;
  c.grab_mode    = CAMERA_GRAB_LATEST;

  if (psramFound()) {
    Serial.println("[CAM] PSRAM found — using SVGA");
    c.frame_size   = FRAMESIZE_SVGA;
    c.jpeg_quality = 10;
    c.fb_count     = 2;
    c.fb_location  = CAMERA_FB_IN_PSRAM;
  } else {
    Serial.println("[CAM] No PSRAM — falling back to QVGA");
    c.frame_size   = FRAMESIZE_QVGA;
    c.jpeg_quality = 12;
    c.fb_count     = 1;
    c.fb_location  = CAMERA_FB_IN_DRAM;
  }

  esp_err_t err = esp_camera_init(&c);
  if (err != ESP_OK) {
    Serial.printf("[CAM] Init FAILED: 0x%x\n", err);
    return false;
  }
  Serial.println("[CAM] OV2640 init OK");
  return true;
}

// Serves a single JPEG snapshot
void handleCapture() {
  camera_fb_t *fb = esp_camera_fb_get();
  if (!fb) { server.send(500, "text/plain", "Capture failed"); return; }
  server.sendHeader("Content-Disposition", "inline; filename=snap.jpg");
  server.send_P(200, "image/jpeg", (const char *)fb->buf, fb->len);
  esp_camera_fb_return(fb);
}

// Serves an MJPEG stream — refreshes continuously in the browser
void handleStream() {
  WiFiClient client = server.client();
  client.println("HTTP/1.1 200 OK");
  client.println("Content-Type: multipart/x-mixed-replace; boundary=frame");
  client.println();

  while (client.connected()) {
    camera_fb_t *fb = esp_camera_fb_get();
    if (!fb) break;

    client.printf("--frame\r\nContent-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n", fb->len);
    client.write(fb->buf, fb->len);
    client.println();
    esp_camera_fb_return(fb);
  }
}

void handleRoot() {
  server.send(200, "text/html",
    "<html><body style='background:#000;text-align:center'>"
    "<h2 style='color:#fff'>ESP32-CAM Test</h2>"
    "<img src='/stream' style='max-width:100%'><br><br>"
    "<a href='/capture' style='color:#0af'>Single snapshot</a>"
    "</body></html>");
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("\n[TEST] ESP32-CAM boot");

  pinMode(FLASH_LED, OUTPUT);
  digitalWrite(FLASH_LED, LOW);

  if (!initCamera()) {
    Serial.println("[TEST] Halting.");
    while (true) delay(1000);
  }

  // Quick capture test — just to confirm a frame comes out
  camera_fb_t *fb = esp_camera_fb_get();
  if (fb) {
    Serial.printf("[TEST] First frame: %u bytes — camera is working\n", fb->len);
    esp_camera_fb_return(fb);
  } else {
    Serial.println("[TEST] WARNING: first capture returned null");
  }

  Serial.printf("[WiFi] Connecting to '%s'", WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED) { delay(500); Serial.print("."); }
  Serial.printf("\n[WiFi] Connected: http://%s/\n", WiFi.localIP().toString().c_str());
  Serial.println("       Open that URL in your browser to see the live feed.");

  server.on("/",        handleRoot);
  server.on("/stream",  handleStream);
  server.on("/capture", handleCapture);
  server.begin();
}

void loop() {
  server.handleClient();
}
