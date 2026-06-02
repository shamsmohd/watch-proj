#pragma once
#include <Wire.h>
#include <Adafruit_MLX90614.h>
#include <MPU9250_asukiaaa.h>        // by asukiaaa
#include "MAX30105.h"                // SparkFun MAX3010x library
#include "heartRate.h"               // SparkFun heart rate algorithm
#include "config.h"

// ─── Sensor objects ───────────────────────────────────────────────────────────
static Adafruit_MLX90614 mlx;
static MPU9250_asukiaaa   mpu;
static MAX30105           particleSensor;

// ─── Reading result ───────────────────────────────────────────────────────────
struct SensorData {
    float  heartRate;       // bpm  (-1 = invalid)
    float  spO2;            // %    (-1 = invalid)
    float  bodyTempC;       // °C from IR sensor
    float  ambientTempC;    // °C
    float  accelX, accelY, accelZ;  // g
    float  gyroX,  gyroY,  gyroZ;  // °/s
    int    steps;                   // cumulative steps this session
    bool   valid;
};

// ─── Heart rate / SpO2 globals ────────────────────────────────────────────────
static const byte RATE_SIZE = 4;
static byte       rates[RATE_SIZE];
static byte       rateSpot = 0;
static long       lastBeat = 0;
static float      beatsPerMinute;
static float      beatAvg;

bool sensorsInit(TwoWire &wire) {
    bool ok = true;

    // MLX90614 — try up to 3 times with a short delay between attempts
    bool mlxOk = false;
    for (int attempt = 1; attempt <= 3; attempt++) {
        delay(50);
        if (mlx.begin(MLX90614_ADDR, &wire)) {
            mlxOk = true;
            break;
        }
        Serial.printf("[SENSOR] MLX90614 attempt %d failed\n", attempt);
    }
    if (mlxOk) {
        Serial.println("[SENSOR] MLX90614 OK");
    } else {
        Serial.println("[SENSOR] MLX90614 not found — check VCC=3V3, SDA=GPIO13, SCL=GPIO15");
        ok = false;
    }

    // MPU-9250/6500
    mpu.setWire(&wire);
    mpu.beginAccel();
    mpu.beginGyro();
    Serial.println("[SENSOR] MPU-9250 OK");

    // MAX30102
    if (!particleSensor.begin(wire, I2C_SPEED_FAST)) {
        Serial.println("[SENSOR] MAX30102 not found");
        ok = false;
    } else {
        // Low power, wrist-mount settings
        particleSensor.setup(60, 4, 2, 100, 411, 4096);
        particleSensor.setPulseAmplitudeRed(0x0A);
        particleSensor.setPulseAmplitudeGreen(0);
        Serial.println("[SENSOR] MAX30102 OK");
    }

    return ok;
}

// Collect heart rate for ~10 seconds and return average bpm and SpO2 estimate
SensorData readSensors() {
    SensorData data = {};
    data.valid = false;

    // ── Temperature ──────────────────────────────────────────────────────────
    data.bodyTempC    = mlx.readObjectTempC();
    data.ambientTempC = mlx.readAmbientTempC();

    // ── IMU ──────────────────────────────────────────────────────────────────
    if (mpu.accelUpdate() == 0) {
        data.accelX = mpu.accelX();
        data.accelY = mpu.accelY();
        data.accelZ = mpu.accelZ();
    }
    if (mpu.gyroUpdate() == 0) {
        data.gyroX = mpu.gyroX();
        data.gyroY = mpu.gyroY();
        data.gyroZ = mpu.gyroZ();
    }

    // ── Heart rate (blocking ~10 s sample window) ─────────────────────────
    unsigned long deadline = millis() + 10000;
    int validReadings = 0;
    long irBuffer[100], redBuffer[100];
    int bufIdx = 0;

    while (millis() < deadline && bufIdx < 100) {
        while (particleSensor.available() == false)
            particleSensor.check();

        long ir  = particleSensor.getIR();
        long red = particleSensor.getRed();
        particleSensor.nextSample();

        if (ir < 50000) continue;  // finger not detected

        irBuffer[bufIdx]  = ir;
        redBuffer[bufIdx] = red;
        bufIdx++;

        if (checkForBeat(ir)) {
            long delta = millis() - lastBeat;
            lastBeat = millis();
            beatsPerMinute = 60.0f / (delta / 1000.0f);
            if (beatsPerMinute > 20 && beatsPerMinute < 255) {
                rates[rateSpot++] = (byte)beatsPerMinute;
                rateSpot %= RATE_SIZE;
                beatAvg = 0;
                for (byte x = 0; x < RATE_SIZE; x++) beatAvg += rates[x];
                beatAvg /= RATE_SIZE;
                validReadings++;
            }
        }
    }

    if (validReadings >= 2) {
        data.heartRate = beatAvg;
        // Simple SpO2 estimate (R-value method; needs calibration)
        float acRed = 0, acIR = 0, dcRed = 0, dcIR = 0;
        for (int i = 0; i < bufIdx; i++) {
            dcRed += redBuffer[i]; dcIR += irBuffer[i];
        }
        dcRed /= bufIdx; dcIR /= bufIdx;
        for (int i = 0; i < bufIdx; i++) {
            acRed += abs(redBuffer[i] - dcRed);
            acIR  += abs(irBuffer[i]  - dcIR);
        }
        float R = (acRed / dcRed) / (acIR / dcIR);
        data.spO2 = 110.0f - 25.0f * R;   // empirical approximation
        data.spO2 = constrain(data.spO2, 80.0f, 100.0f);
        data.valid = true;
    } else {
        data.heartRate = -1;
        data.spO2      = -1;
        data.valid     = true;  // temperature + IMU still valid
    }

    return data;
}

// Basic step counter from accelerometer magnitude peaks
static float prevMag = 0;
static int   stepCount = 0;

void resetStepCount() {
    stepCount = 0;
    prevMag   = 0;
}

int updateStepCount() {
    if (mpu.accelUpdate() != 0) return stepCount;
    float mag = sqrt(
        pow(mpu.accelX(), 2) +
        pow(mpu.accelY(), 2) +
        pow(mpu.accelZ(), 2)
    );
    if (mag > 1.2f && prevMag <= 1.2f) stepCount++;
    prevMag = mag;
    return stepCount;
}
