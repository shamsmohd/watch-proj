# Watch — Connection Schema

## Overview

```
                    ┌─────────────────┐
                    │  BREADBOARD     │
                    │  (+) ─── 3V3   │◄── ESP32 DevKit V1 (3V3)
                    │  (−) ─── GND   │◄── ESP32 DevKit V1 (GND)
                    └────────┬────────┘
                             │
              ┌──────────────┼──────────────┬──────────────┐
              ▼              ▼              ▼              ▼
        ┌──────────┐  ┌──────────┐  ┌──────────┐  ┌──────────┐
        │ MPU-9250 │  │  GY-906  │  │ MAX30102 │  │ TTP-223B │
        └──────────┘  └──────────┘  └──────────┘  └──────────┘
```

---

## ESP32 DevKit V1 — Full Pin Map

```
                           USB
             ┌──────────────────────────┐
        3V3 ─┤ 3V3                 VIN ├─ (not used)
        GND ─┤ GND                 GND ├─
            ─┤ GPIO15 ◄── SCL     GPIO13├─ ► SDA
            ─┤ GPIO2  (LED)       GPIO12├─
            ─┤ GPIO0              GPIO14├─
            ─┤ GPIO0              GPIO14├─
            ─┤ GPIO4 ◄── BTN     GPIO27├─
            ─┤ GPIO16 ► CAM-TRIG GPIO26├─
            ─┤ GPIO17             GPIO25├─
            ─┤ GPIO5              GPIO33├─
            ─┤ GPIO18             GPIO32├─
            ─┤ GPIO19             GPIO35├─
            ─┤ GPIO21             GPIO34├─
            ─┤ GPIO3 (RX)         GPIO39├─
            ─┤ GPIO1 (TX)         GPIO36├─
            ─┤ GPIO22               EN  ├─
            ─┤ GPIO23                  ├─
             └──────────────────────────┘

  USED PINS:
  ├── GPIO13 → SDA  (shared by MPU-9250, GY-906, MAX30102)
  ├── GPIO15 → SCL  (shared by MPU-9250, GY-906, MAX30102)
  ├── GPIO4  → Push button (other leg to GND)
  ├── GPIO16 → Camera trigger wire → ESP32-CAM GPIO13
  ├── 3V3    → all sensor VCC via breadboard (+) rail
  ├── GND    → all sensor GND via breadboard (−) rail
  └── GPIO2  → onboard LED (status indicator, no wiring needed)
```

---

## Sensor Connections

### MPU-9250 / 6500
```
  MPU-9250 pin        Connects to
  ────────────        ───────────
  VCC         ──────► (+) rail (3V3)
  GND         ──────► (−) rail (GND)
  SDA         ──────► GPIO13
  SCL         ──────► GPIO15
  AD0         ──────► (−) rail (GND)   ← sets I2C address to 0x68
  NCS         ──────► (+) rail (3V3)   ← disables SPI, forces I2C mode
  INT                  not connected
```

### GY-906 (MLX90614)
```
  GY-906 pin          Connects to
  ──────────          ───────────
  VCC         ──────► (+) rail (3V3)   ⚠️ MUST be 3V3, never 5V
  GND         ──────► (−) rail (GND)
  SDA         ──────► GPIO13
  SCL         ──────► GPIO15
```

### MH-ET LIVE MAX30102
```
  MAX30102 pin        Connects to
  ────────────        ───────────
  VIN         ──────► (+) rail (3V3)
  GND         ──────► (−) rail (GND)
  SDA         ──────► GPIO13
  SCL         ──────► GPIO15
  INT                  not connected
```

### Push Button (replaces TTP-223B)
```
  Button leg 1  ──────► GPIO4
  Button leg 2  ──────► (−) rail (GND)

  No resistor needed — firmware uses INPUT_PULLUP internally.

  Press types:
  ├── Short press  (< 800 ms)   → health reading + Supabase upload
  ├── Long press   (0.8 – 3 s)  → reset step counter
  ├── Very long    (> 3 s)      → signal ESP32-CAM to take food photo
  └── Double press              → config reset (clears WiFi + UUID)
```

---

## I2C Bus (how 3 sensors share 2 wires)

```
GPIO13 (SDA) ────┬──── MPU-9250  SDA
                 ├──── GY-906    SDA
                 └──── MAX30102  SDA

GPIO15 (SCL) ────┬──── MPU-9250  SCL
                 ├──── GY-906    SCL
                 └──── MAX30102  SCL

  Wire them by plugging all SDA pins into the same breadboard row,
  and all SCL pins into another breadboard row.

  I2C Addresses (no conflicts):
  ├── MPU-9250  → 0x68
  ├── GY-906    → 0x5A
  └── MAX30102  → 0x57
```

---

## Breadboard Layout (top view)

```
  (+) ══════════════════════════════════════ 3V3 rail
  (−) ══════════════════════════════════════ GND rail

  row 1:  ESP32 3V3  ──── (+) rail
  row 2:  ESP32 GND  ──── (−) rail
  row 3:  ESP32 GPIO13 ─── [SDA junction row]
  row 4:  ESP32 GPIO15 ─── [SCL junction row]
  row 5:  ESP32 GPIO12 ─── TTP-223B SIG

  row 10: [SDA junction] ─── MPU SDA ─── GY SDA ─── MAX SDA
  row 11: [SCL junction] ─── MPU SCL ─── GY SCL ─── MAX SCL
```

---

## ESP32-CAM (food camera — separate board)

```
  ESP32-CAM pin       Connects to
  ─────────────       ───────────
  5V          ──────► 5V power supply (its own, not from DevKit)
  GND         ──────► GND
  [everything else]   not connected — OV2640 camera already on board
```

No sensor wiring needed on the ESP32-CAM.
Powers up, connects to WiFi, captures food photos independently.

---

## Power

```
  ESP32 DevKit V1  ──► powered via USB to laptop / power bank
  ESP32-CAM        ──► powered via its own USB / 5V supply
  All sensors      ──► powered from ESP32 DevKit V1's 3V3 pin
                       (through breadboard + rail)
```

---

## Quick Check Before Powering On

  [ ] MPU-9250 AD0 pin wired to GND (not floating)
  [ ] MPU-9250 NCS pin wired to 3V3 (not floating)
  [ ] GY-906 VCC on 3V3 rail (NOT 5V)
  [ ] All 3 sensor SDA wires on the same breadboard row as GPIO13
  [ ] All 3 sensor SCL wires on the same breadboard row as GPIO15
  [ ] Button: one leg on GPIO4, other leg on GND rail
  [ ] Trigger wire: DevKit V1 GPIO16 → ESP32-CAM GPIO13
  [ ] Common GND between DevKit V1 and ESP32-CAM
  [ ] ESP32-CAM on its own 5V supply
