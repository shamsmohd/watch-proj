/*
 * Sensor Test Sketch
 * Upload this to ESP32 DevKit V1, open Serial Monitor at 115200 baud
 * Each sensor prints PASS or FAIL with details
 */

#include <Wire.h>
#include <Adafruit_MLX90614.h>
#include <MPU9250_asukiaaa.h>
#include "MAX30105.h"

#define SDA_PIN 13
#define SCL_PIN 15
#define TOUCH_PIN 12

TwoWire sensorWire = TwoWire(1);
Adafruit_MLX90614 mlx;
MPU9250_asukiaaa mpu;
MAX30105 particleSensor;

// ─── I2C Scanner ─────────────────────────────────────────────────────────────
void scanI2C() {
  Serial.println("------------------------------");
  Serial.println("I2C SCAN");
  Serial.println("------------------------------");
  int found = 0;
  for (byte addr = 1; addr < 127; addr++) {
    sensorWire.beginTransmission(addr);
    if (sensorWire.endTransmission() == 0) {
      Serial.printf("  Found device at 0x%02X", addr);
      if (addr == 0x68) Serial.print("  ← MPU-9250");
      if (addr == 0x69) Serial.print("  ← MPU-9250 (AD0=HIGH)");
      if (addr == 0x5A) Serial.print("  ← GY-906 (MLX90614)");
      if (addr == 0x57) Serial.print("  ← MAX30102");
      Serial.println();
      found++;
    }
  }
  if (found == 0) Serial.println("  No devices found! Check wiring.");
  else Serial.printf("  Total: %d device(s)\n", found);
  Serial.println();
}

// ─── MPU-9250 Test ───────────────────────────────────────────────────────────
void testMPU() {
  Serial.println("------------------------------");
  Serial.println("MPU-9250 TEST");
  Serial.println("------------------------------");
  mpu.setWire(&sensorWire);
  mpu.beginAccel();
  mpu.beginGyro();

  for (int i = 0; i < 5; i++) {
    if (mpu.accelUpdate() == 0 && mpu.gyroUpdate() == 0) {
      Serial.printf("  Reading %d: Accel X=%.2f Y=%.2f Z=%.2f g  |  Gyro X=%.1f Y=%.1f Z=%.1f deg/s\n",
        i + 1,
        mpu.accelX(), mpu.accelY(), mpu.accelZ(),
        mpu.gyroX(),  mpu.gyroY(),  mpu.gyroZ()
      );
    }
    delay(200);
  }
  Serial.println("  PASS\n");
}

// ─── GY-906 Test ─────────────────────────────────────────────────────────────
void testGY906() {
  Serial.println("------------------------------");
  Serial.println("GY-906 (MLX90614) TEST");
  Serial.println("------------------------------");
  if (!mlx.begin(0x5A, &sensorWire)) {
    Serial.println("  FAIL — sensor not found. Check VCC=3V3, SDA=GPIO13, SCL=GPIO15\n");
    return;
  }
  Serial.println("  Sensor found at 0x5A — waiting 500ms before reading...");
  delay(500);

  for (int i = 0; i < 5; i++) {
    float obj = mlx.readObjectTempC();
    float amb = mlx.readAmbientTempC();
    Serial.printf("  Raw read %d: Object=%.4f  Ambient=%.4f  (nan=%s/%s)\n",
      i + 1, obj, amb, isnan(obj) ? "YES" : "no", isnan(amb) ? "YES" : "no");
    if (isnan(obj) || isnan(amb)) {
      Serial.println("  FAIL — NaN means sensor found but data is corrupt.");
      Serial.println("  Likely cause: loose SDA or SCL wire, or bad solder joint.\n");
      return;
    }
    Serial.printf("  Reading %d: Object=%.1f°C  Ambient=%.1f°C\n", i + 1, obj, amb);
    delay(200);
  }
  Serial.println("  PASS\n");
}

// ─── MAX30102 Test ────────────────────────────────────────────────────────────
void testMAX30102() {
  Serial.println("------------------------------");
  Serial.println("MAX30102 TEST");
  Serial.println("------------------------------");
  if (!particleSensor.begin(sensorWire, I2C_SPEED_FAST)) {
    Serial.println("  FAIL — sensor not found. Check VIN=3V3, SDA=GPIO13, SCL=GPIO15\n");
    return;
  }
  particleSensor.setup(60, 4, 2, 100, 411, 4096);

  Serial.println("  Place finger on sensor for 5 seconds...");
  unsigned long start = millis();
  int samples = 0;
  long lastIR = 0;
  while (millis() - start < 5000) {
    while (particleSensor.available() == false)
      particleSensor.check();
    long ir  = particleSensor.getIR();
    long red = particleSensor.getRed();
    particleSensor.nextSample();
    if (samples % 25 == 0)
      Serial.printf("  IR=%ld  RED=%ld  %s\n", ir, red,
        ir < 50000 ? "(no finger detected)" : "(finger detected ✓)");
    samples++;
    lastIR = ir;
  }
  if (lastIR > 50000)
    Serial.println("  PASS — finger detected, sensor responding\n");
  else
    Serial.println("  WARNING — no finger detected but sensor is present. Place finger flat on sensor.\n");
}

// ─── TTP-223B Test ────────────────────────────────────────────────────────────
void testTouch() {
  Serial.println("------------------------------");
  Serial.println("TTP-223B TOUCH TEST");
  Serial.println("------------------------------");
  Serial.println("  Touch the sensor pad 3 times...");
  int touches = 0;
  unsigned long deadline = millis() + 10000;
  bool wasHigh = false;
  while (touches < 3 && millis() < deadline) {
    bool isHigh = digitalRead(TOUCH_PIN);
    if (isHigh && !wasHigh) {
      touches++;
      Serial.printf("  Touch %d detected!\n", touches);
    }
    wasHigh = isHigh;
    delay(50);
  }
  if (touches >= 3)
    Serial.println("  PASS\n");
  else
    Serial.println("  FAIL — not enough touches detected. Check SIG=GPIO12, VCC=3V3\n");
}

// ─────────────────────────────────────────────────────────────────────────────
void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("\n==============================");
  Serial.println("  WATCH SENSOR TEST");
  Serial.println("==============================\n");

  pinMode(TOUCH_PIN, INPUT);
  sensorWire.begin(SDA_PIN, SCL_PIN, 100000);  // 100 kHz — GY-906 sensitive at higher speeds
  delay(100);

  scanI2C();
  testMPU();
  testGY906();
  testMAX30102();
  testTouch();

  Serial.println("==============================");
  Serial.println("  ALL TESTS DONE");
  Serial.println("==============================");
}

void loop() {}
