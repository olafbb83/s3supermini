# ESP32-S3 Super Mini Air Quality Monitor

A compact air quality monitor built on the ESP32-S3 Super Mini, featuring a BME680 environmental sensor, a 240×320 TFT display, and an RGB status LED.

## Features

- Real-time IAQ (Indoor Air Quality) score via Bosch BSEC algorithm
- Colour-coded air quality feedback on both display and RGB LED
- Temperature, humidity, pressure, eCO2, and bVOC readings
- BSEC calibration state saved to flash — survives reboots
- Serial output for monitoring and debugging

## Hardware

| Component | Details |
|-----------|---------|
| Microcontroller | ESP32-S3 Super Mini |
| Sensor | BME680 (temperature, humidity, pressure, gas) |
| Display | 240×320 TFT SPI — GMT020-02-8P (ST7789 driver) |
| LED | Built-in WS2812B RGB on GPIO 48 |

## Wiring

### BME680 → ESP32-S3 Super Mini (I2C)

| BME680 | GPIO |
|--------|------|
| VCC | 3V3 |
| GND | GND |
| SDA | 8 |
| SCL | 9 |
| SDO | GND (I2C address 0x76) |
| CS | 3V3 (selects I2C mode) |

### TFT Display → ESP32-S3 Super Mini (SPI)

| Display | GPIO |
|---------|------|
| VCC | 3V3 |
| GND | GND |
| SCL (CLK) | 12 |
| SDA (MOSI) | 11 |
| RST | 3 |
| DC | 4 |
| CS | 10 |
| BL | 3V3 |

## Libraries

Install all via Arduino IDE Library Manager:

| Library | Purpose |
|---------|---------|
| BME68x Sensor Library — Bosch Sensortec | BME680 hardware driver |
| BSEC Software Library — Bosch Sensortec | IAQ / eCO2 / bVOC algorithm |
| Adafruit ST7789 | TFT display driver |
| Adafruit GFX Library | Graphics primitives |
| Adafruit NeoPixel | RGB LED control |

`Preferences` (used for flash storage) is built into the ESP32 Arduino core.

### BSEC on ESP32-S3 — required fix

The BSEC library does not ship a precompiled binary for ESP32-S3. Copy the ESP32 binary and register the architecture:

```
# Copy precompiled binary
cp <Arduino>/libraries/BSEC_Software_Library/src/esp32/libalgobsec.a
   <Arduino>/libraries/BSEC_Software_Library/src/esp32s3/libalgobsec.a
```

Then in `BSEC_Software_Library/library.properties` add `esp32s3` to the architectures line:
```
architectures=samd,sam,esp8266,nrf52,esp32,esp32s3,avr
```

### TFT_eSPI — not used

TFT_eSPI crashes on ESP32-S3 due to SPI peripheral mapping differences between ESP32 (LX6) and ESP32-S3 (LX7). Adafruit ST7789 in software SPI mode works reliably and is sufficient for a 3-second update interval.

## Arduino IDE Settings

| Setting | Value |
|---------|-------|
| Board | ESP32S3 Dev Module |
| USB CDC On Boot | Enabled |
| Flash Size | 4MB (or match your board) |

## Display Layout

```
┌─────────────────────────────┐
│ AIR QUALITY        IAQ      │  ← colour-coded banner
│ EXCELLENT          123      │
│                    acc: 3   │
├─────────────────────────────┤
│ Temperature       24.5 C    │
│ Humidity          48.2 %    │
│ Pressure         1013.1 hPa │
│ eCO2              520 ppm   │
│ bVOC             0.42 ppm   │
└─────────────────────────────┘
```

## IAQ Scale

| IAQ | Label | LED colour |
|-----|-------|-----------|
| 0–50 | Excellent | Green |
| 51–100 | Good | Yellow-green |
| 101–150 | Lightly polluted | Orange |
| 151–200 | Moderately polluted | Deep orange |
| 200+ | Poor | Red |
| — | Warming up (acc = 0) | Blue |

## BSEC Calibration

BSEC self-calibrates over time. Accuracy goes from 0 to 3:

- **0** — warming up, readings not reliable
- **1** — low accuracy (~30 min runtime)
- **2** — medium accuracy
- **3** — fully calibrated (several hours on first run)

Calibration state is saved to NVS flash automatically:
- On every accuracy level change
- Every ~10 minutes (200 samples at LP rate)

After the first full calibration, reboots resume at the saved accuracy level immediately.
