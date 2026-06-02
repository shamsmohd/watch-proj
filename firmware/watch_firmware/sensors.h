#pragma once
#include <Wire.h>
#include <Adafruit_MLX90614.h>
#include <MPU9250_asukiaaa.h>        // by asukiaaa
#include "MAX30105.h"                // SparkFun MAX3010x library
#include "spo2_algorithm.h"          // Maxim HR + SpO2 algorithm (ships with SparkFun lib)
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

bool sensorsInit(TwoWire &wire) {
    bool ok = true;

    // MPU-9250 first — warms up the I2C bus with real reads before MLX90614
    mpu.setWire(&wire);
    mpu.beginAccel();
    mpu.beginGyro();
    for (int i = 0; i < 5; i++) {
        mpu.accelUpdate();
        mpu.gyroUpdate();
        delay(200);
    }
    Serial.println("[SENSOR] MPU-9250 OK");

    bool mlxOk = false;
    for (int attempt = 1; attempt <= 3; attempt++) {
        if (mlx.begin(MLX_I2C_ADDR, &wire)) {
            mlxOk = true;
            break;
        }
        delay(200);
    }
    if (mlxOk) {
        Serial.println("[SENSOR] MLX90614 OK");
    } else {
        Serial.println("[SENSOR] MLX90614 not found — check VCC=3V3, SDA=GPIO13, SCL=GPIO15");
        ok = false;
    }

    // MAX30102
    if (!particleSensor.begin(wire, I2C_SPEED_FAST)) {
        Serial.println("[SENSOR] MAX30102 not found");
        ok = false;
    } else {
        // setup(ledBrightness, sampleAverage, ledMode, sampleRate, pulseWidth, adcRange)
        // ledMode=2 → Red + IR both on (required for SpO2)
        // sampleAverage=4 @ sampleRate=100 → 25 Hz effective = Maxim algo's FreqS
        particleSensor.setup(0x1F, 4, 2, 100, 411, 4096);
        particleSensor.setPulseAmplitudeRed(0x24);   // drive Red LED hard enough for a real pulse
        particleSensor.setPulseAmplitudeIR(0x24);    // checkForBeat / SpO2 reads the IR channel
        particleSensor.setPulseAmplitudeGreen(0);
        Serial.println("[SENSOR] MAX30102 OK");
    }
    // Reset I2C clock back to 100kHz — MAX30102 begin() sets it to 400kHz
    // which causes MLX90614 reads to return NaN
    wire.setClock(100000);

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

    // ── Heart rate + SpO2 via Maxim algorithm ─────────────────────────────
    // The Maxim algo is hard-wired to BUFFER_SIZE (100) samples = 4 s @ 25 Hz.
    // To get a steadier reading we run NUM_PASSES windows back-to-back (8 s
    // total) and average the valid HR/SpO2 results.
    const int NUM_PASSES = 2;
    uint32_t irBuffer[BUFFER_SIZE];
    uint32_t redBuffer[BUFFER_SIZE];

    bool   fingerSeen = false;
    long   hrSum = 0,   spo2Sum = 0;
    int    hrCount = 0, spo2Count = 0;

    Serial.printf("[HR] Collecting %d s of samples — keep finger still...\n",
        NUM_PASSES * 4);

    for (int pass = 0; pass < NUM_PASSES; pass++) {
        for (int i = 0; i < BUFFER_SIZE; i++) {
            while (particleSensor.available() == false)
                particleSensor.check();

            redBuffer[i] = particleSensor.getRed();
            irBuffer[i]  = particleSensor.getIR();
            particleSensor.nextSample();

            if (irBuffer[i] > 50000) fingerSeen = true;

            if (i % 50 == 0)
                Serial.printf("[HR] pass %d sample %d  IR=%lu  %s\n",
                    pass + 1, i, (unsigned long)irBuffer[i],
                    irBuffer[i] < 50000 ? "(no finger)" : "(finger OK)");
        }

        int32_t spo2;       int8_t spo2Valid;
        int32_t heartRate;  int8_t hrValid;
        maxim_heart_rate_and_oxygen_saturation(
            irBuffer, BUFFER_SIZE, redBuffer,
            &spo2, &spo2Valid, &heartRate, &hrValid);

        Serial.printf("[HR] pass %d → HR=%ld (valid=%d)  SpO2=%ld (valid=%d)\n",
            pass + 1, (long)heartRate, hrValid, (long)spo2, spo2Valid);

        if (hrValid && heartRate > 20 && heartRate < 255) {
            hrSum += heartRate; hrCount++;
        }
        if (spo2Valid && spo2 > 0 && spo2 <= 100) {
            spo2Sum += spo2; spo2Count++;
        }
    }

    data.heartRate = (fingerSeen && hrCount   > 0) ? (float)hrSum   / hrCount   : -1;
    data.spO2      = (fingerSeen && spo2Count > 0) ? (float)spo2Sum / spo2Count : -1;
    data.valid     = true;  // temperature + IMU always valid even if HR/SpO2 fail

    Serial.printf("[HR] averaged → HR=%.0f bpm (%d/%d valid)  SpO2=%.0f%% (%d/%d valid)\n",
        data.heartRate, hrCount, NUM_PASSES, data.spO2, spo2Count, NUM_PASSES);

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
