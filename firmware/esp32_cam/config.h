#pragma once

// ============================================================================
//  ESP32-CAM (AI-Thinker) — Food camera config
//  Pairs with the DevKit V1 watch: a "very long" button press pulses
//  DevKit GPIO16 → this board's TRIGGER_PIN, telling it to photograph food.
// ============================================================================

// ─── Supabase (same project as the watch + Flutter app) ──────────────────────
#define SUPABASE_URL      "https://gmdosbaezuykmyuiidhk.supabase.co"
#define SUPABASE_ANON_KEY "eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9.eyJpc3MiOiJzdXBhYmFzZSIsInJlZiI6ImdtZG9zYmFlenV5a215dWlpZGhrIiwicm9sZSI6ImFub24iLCJpYXQiOjE3NzMxNzg5NjYsImV4cCI6MjA4ODc1NDk2Nn0.w1_wDYwuOSoX3QpaDjryGdV86j2qrNKJrAxMSKLM-a0"

// ─── Food Model API (deployed FastAPI server) ────────────────────────────────
// POST multipart field "image" → returns { detections:[...], totals:{...} }
#define FOOD_API_URL     "https://ai-api-9005.onrender.com/predict"

// ─── Trigger input from the watch (DevKit V1 GPIO17 → CAM GPIO13) ────────────
// DevKit pulses this HIGH for ~500 ms on a "very long" press.
#define TRIGGER_PIN  13

// ─── On-board LEDs (AI-Thinker) ──────────────────────────────────────────────
#define STATUS_LED   33   // small red LED on the back (active LOW)
#define FLASH_LED     4   // bright white flash LED next to the lens

// ─── AI-Thinker ESP32-CAM pin map (OV2640) ───────────────────────────────────
#define CAM_PIN_PWDN    32
#define CAM_PIN_RESET   -1   // not wired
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
