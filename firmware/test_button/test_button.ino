/*
 * Button Test Sketch
 * Upload to ESP32 DevKit V1, open Serial Monitor at 115200 baud
 * Tests all 4 press types: short, long, very long, double
 *
 * Wiring: button leg 1 → GPIO4, button leg 2 → GND
 */

#define BTN_PIN           4
#define BTN_DEBOUNCE_MS  30
#define BTN_LONG_MS      800
#define BTN_VERY_LONG_MS 3000
#define BTN_DOUBLE_GAP_MS 400

void setup() {
    Serial.begin(115200);
    pinMode(BTN_PIN, INPUT_PULLUP);
    delay(500);
    Serial.println("\n==============================");
    Serial.println("  BUTTON TEST");
    Serial.println("  GPIO4, INPUT_PULLUP");
    Serial.println("==============================");
    Serial.println("Waiting for button presses...\n");
    Serial.println("  Short press  (<800 ms)   → health reading");
    Serial.println("  Long press   (0.8–3 s)   → step reset");
    Serial.println("  Very long    (>3 s)      → camera trigger");
    Serial.println("  Double press             → config reset\n");
}

void loop() {
    // Wait for press
    if (digitalRead(BTN_PIN) == HIGH) return;

    delay(BTN_DEBOUNCE_MS);
    if (digitalRead(BTN_PIN) == HIGH) return;  // spurious

    Serial.print("Button pressed — holding");
    unsigned long pressStart = millis();

    // Wait for release, print dots every 200 ms
    unsigned long lastDot = millis();
    while (digitalRead(BTN_PIN) == LOW) {
        if (millis() - lastDot >= 200) {
            Serial.print(".");
            lastDot = millis();
        }
        delay(10);
    }

    unsigned long held = millis() - pressStart;
    Serial.printf(" released after %lu ms\n", held);

    if (held < BTN_DEBOUNCE_MS) {
        Serial.println("  → ignored (too short, noise)\n");
        return;
    }

    if (held >= BTN_VERY_LONG_MS) {
        Serial.println("  → VERY LONG PRESS ✓  (would trigger camera)\n");
        return;
    }

    if (held >= BTN_LONG_MS) {
        Serial.println("  → LONG PRESS ✓  (would reset step count)\n");
        return;
    }

    // Short press — check for double
    delay(BTN_DEBOUNCE_MS);
    unsigned long gapStart = millis();
    bool isDouble = false;
    while (millis() - gapStart < BTN_DOUBLE_GAP_MS) {
        if (digitalRead(BTN_PIN) == LOW) {
            while (digitalRead(BTN_PIN) == LOW) delay(10);
            isDouble = true;
            break;
        }
        delay(10);
    }

    if (isDouble)
        Serial.println("  → DOUBLE PRESS ✓  (would reset config)\n");
    else
        Serial.println("  → SHORT PRESS ✓  (would trigger health reading)\n");
}
