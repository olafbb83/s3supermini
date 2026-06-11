#include <Wire.h>
#include <SPI.h>
#include <Preferences.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <Adafruit_NeoPixel.h>
#include "bsec.h"

// Display
#define TFT_CS   10
#define TFT_DC    4
#define TFT_RST   3
#define TFT_MOSI 11
#define TFT_SCLK 12

// BME680
#define SDA_PIN   8
#define SCL_PIN   9

// RGB LED
#define RGB_PIN  48
#define NUM_LEDS  1

// Save state every 200 samples (~10 min at LP rate) or on accuracy change
#define STATE_SAVE_PERIOD 200

Adafruit_ST7789   tft = Adafruit_ST7789(TFT_CS, TFT_DC, TFT_MOSI, TFT_SCLK, TFT_RST);
Adafruit_NeoPixel led(NUM_LEDS, RGB_PIN, NEO_GRB + NEO_KHZ800);
Bsec              iaqSensor;
Preferences       prefs;

uint8_t bsecState[BSEC_MAX_STATE_BLOB_SIZE];
uint8_t lastAccuracy  = 255;  // force save check on first reading
uint16_t sampleCount  = 0;

// ── BSEC state persistence ────────────────────────────────────────────────────

void loadBsecState() {
  prefs.begin("bsec", true);
  size_t len = prefs.getBytesLength("state");
  if (len == BSEC_MAX_STATE_BLOB_SIZE) {
    prefs.getBytes("state", bsecState, len);
    iaqSensor.setState(bsecState);
    Serial.println("BSEC state loaded from flash");
  } else {
    Serial.println("No BSEC state in flash, starting fresh");
  }
  prefs.end();
}

void saveBsecState() {
  iaqSensor.getState(bsecState);
  prefs.begin("bsec", false);
  prefs.putBytes("state", bsecState, BSEC_MAX_STATE_BLOB_SIZE);
  prefs.end();
  Serial.println("BSEC state saved to flash");
}

// ── helpers ───────────────────────────────────────────────────────────────────

uint16_t iaqColor565(float iaq, int acc) {
  if (acc == 0)      return tft.color565(0,   0,   255);
  if (iaq <= 50)     return tft.color565(0,   220, 0);
  if (iaq <= 100)    return tft.color565(150, 255, 0);
  if (iaq <= 150)    return tft.color565(255, 165, 0);
  if (iaq <= 200)    return tft.color565(255, 80,  0);
  return                    tft.color565(255, 0,   0);
}

const char* iaqLabel(float iaq, int acc) {
  if (acc == 0)   return "WARMING UP";
  if (iaq <= 50)  return "EXCELLENT ";
  if (iaq <= 100) return "GOOD      ";
  if (iaq <= 150) return "LIGHT POLL";
  if (iaq <= 200) return "MODERATE  ";
  return                  "POOR      ";
}

void setLedColor(float iaq, int acc) {
  if (acc == 0)        led.setPixelColor(0, led.Color(0,   0,   255));
  else if (iaq <= 50)  led.setPixelColor(0, led.Color(0,   220, 0));
  else if (iaq <= 100) led.setPixelColor(0, led.Color(150, 255, 0));
  else if (iaq <= 150) led.setPixelColor(0, led.Color(255, 165, 0));
  else if (iaq <= 200) led.setPixelColor(0, led.Color(255, 80,  0));
  else                 led.setPixelColor(0, led.Color(255, 0,   0));
  led.show();
}

void drawRow(int y, const char* label, float value, const char* unit, uint8_t decimals) {
  tft.setTextSize(1);
  tft.setTextColor(ST77XX_CYAN, ST77XX_BLACK);
  tft.setCursor(8, y);
  tft.print(label);

  tft.setTextSize(2);
  tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
  tft.setCursor(110, y - 4);
  tft.print(value, decimals);
  tft.print(" ");
  tft.print(unit);
  tft.print("   ");
}

void drawDashboard(float iaq, int acc, float temp, float hum, float pres, float co2, float voc) {
  uint16_t color = iaqColor565(iaq, acc);

  tft.fillRect(0, 0, 240, 58, color);
  tft.setTextColor(ST77XX_BLACK);

  tft.setTextSize(1);
  tft.setCursor(8, 6);
  tft.print("AIR QUALITY");
  tft.setTextSize(2);
  tft.setCursor(8, 20);
  tft.print(iaqLabel(iaq, acc));

  tft.setTextSize(1);
  tft.setCursor(168, 6);
  tft.print("IAQ");
  tft.setTextSize(3);
  tft.setCursor(155, 18);
  char buf[8];
  snprintf(buf, sizeof(buf), "%3d", (int)iaq);
  tft.print(buf);
  tft.setTextSize(1);
  tft.setCursor(168, 46);
  tft.print("acc:");
  tft.print(acc);

  tft.drawFastHLine(0, 60, 240, ST77XX_CYAN);

  drawRow( 74, "Temperature",  temp, "C",   1);
  drawRow( 99, "Humidity",     hum,  "%",   1);
  drawRow(124, "Pressure",     pres, "hPa", 1);
  drawRow(149, "eCO2",         co2,  "ppm", 0);
  drawRow(174, "bVOC",         voc,  "ppm", 2);
}

// ── setup / loop ──────────────────────────────────────────────────────────────

void setup() {
  Serial.begin(115200);
  delay(3000);

  led.begin();
  led.setBrightness(50);
  led.setPixelColor(0, led.Color(0, 0, 255));
  led.show();

  tft.init(240, 320);
  tft.setRotation(2);
  tft.fillScreen(ST77XX_BLACK);
  tft.setTextColor(ST77XX_WHITE);
  tft.setTextSize(2);
  tft.setCursor(40, 150);
  tft.print("Initializing...");

  Wire.begin(SDA_PIN, SCL_PIN);
  iaqSensor.begin(BME68X_I2C_ADDR_LOW, Wire);

  bsec_virtual_sensor_t sensors[] = {
    BSEC_OUTPUT_IAQ,
    BSEC_OUTPUT_CO2_EQUIVALENT,
    BSEC_OUTPUT_BREATH_VOC_EQUIVALENT,
    BSEC_OUTPUT_SENSOR_HEAT_COMPENSATED_TEMPERATURE,
    BSEC_OUTPUT_SENSOR_HEAT_COMPENSATED_HUMIDITY,
    BSEC_OUTPUT_RAW_PRESSURE,
    BSEC_OUTPUT_STABILIZATION_STATUS,
    BSEC_OUTPUT_RUN_IN_STATUS,
  };
  iaqSensor.updateSubscription(sensors, sizeof(sensors) / sizeof(sensors[0]), BSEC_SAMPLE_RATE_LP);

  loadBsecState();

  tft.fillScreen(ST77XX_BLACK);
  Serial.println("Ready");
}

void loop() {
  if (!iaqSensor.run()) return;

  float iaq  = iaqSensor.iaq;
  int   acc  = iaqSensor.iaqAccuracy;
  float temp = iaqSensor.temperature;
  float hum  = iaqSensor.humidity;
  float pres = iaqSensor.pressure / 100.0;
  float co2  = iaqSensor.co2Equivalent;
  float voc  = iaqSensor.breathVocEquivalent;

  drawDashboard(iaq, acc, temp, hum, pres, co2, voc);
  setLedColor(iaq, acc);

  Serial.printf("IAQ: %.1f (%d) | %.1f°C | %.1f%% | %.1f hPa | eCO2: %.0f | bVOC: %.2f\n",
    iaq, acc, temp, hum, pres, co2, voc);

  // Save on accuracy increase or every STATE_SAVE_PERIOD samples
  if (acc != lastAccuracy) {
    lastAccuracy = acc;
    saveBsecState();
  } else if (++sampleCount >= STATE_SAVE_PERIOD) {
    sampleCount = 0;
    saveBsecState();
  }
}
