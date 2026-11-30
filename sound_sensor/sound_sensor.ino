/*
 * ============================================================
 *  Noise Pollution Monitoring System
 * ============================================================
 *  Hardware : ESP32 + Analog Sound Sensor + 16×2 I2C LCD
 *             + 2× LED (Green / Red)
 *
 *  Wiring
 *  ──────────────────────────────────────────────────────────
 *  Sound Sensor (KY-038 / MAX4466 / LM393)
 *    AO   → GPIO34
 *    VCC  → 3.3 V
 *    GND  → GND
 *
 *  16×2 I2C LCD (address 0x27 — try 0x3F if blank)
 *    SDA  → GPIO21
 *    SCL  → GPIO22
 *    VCC  → 5 V (Vin)
 *    GND  → GND
 *
 *  LEDs
 *    Green  Anode → GPIO25 → 220Ω → GND
 *    Red    Anode → GPIO27 → 220Ω → GND
 * ============================================================
 */

const int SPLASH_SECONDS = 2;

const int  COUNTER_STEP_MS  =   15;
const int  COUNTER_HOLD_MS  = 1000;
const int  RESET_SECONDS    =   10;

#include <Wire.h>

#define LCD_ADDR 0x27
#define LCD_COLS 16
#define LCD_ROWS  2

void lcdSendByte(uint8_t data, uint8_t mode) {
  uint8_t hi = (data & 0xF0) | mode | 0x08;
  uint8_t lo = ((data << 4) & 0xF0) | mode | 0x08;
  Wire.beginTransmission(LCD_ADDR);
  Wire.write(hi | 0x04); Wire.write(hi);
  Wire.write(lo | 0x04); Wire.write(lo);
  Wire.endTransmission();
  delayMicroseconds(50);
}

void lcdCmd(uint8_t cmd)  { lcdSendByte(cmd, 0x00); }
void lcdChar(uint8_t ch)  { lcdSendByte(ch,  0x01); }

void lcdInit() {
  delay(50);
  for (int i = 0; i < 3; i++) {
    Wire.beginTransmission(LCD_ADDR);
    Wire.write(0x3C); Wire.write(0x38);
    Wire.endTransmission();
    delay(5);
  }
  Wire.beginTransmission(LCD_ADDR);
  Wire.write(0x2C); Wire.write(0x28);
  Wire.endTransmission();
  delay(2);
  lcdCmd(0x28);
  lcdCmd(0x0C);
  lcdCmd(0x06);
  lcdCmd(0x01);
  delay(2);
}

void lcdSetCursor(uint8_t col, uint8_t row) {
  lcdCmd((row == 0) ? (0x80 + col) : (0xC0 + col));
}

void lcdPrint(String s) {
  for (size_t i = 0; i < s.length(); i++) lcdChar(s[i]);
}

void lcdClear() { lcdCmd(0x01); delay(2); }

#define SOUND_ANALOG_PIN 34
#define LED_GREEN        25
#define LED_RED          27

#define DB_MIN    0
#define DB_MAX  500
#define ADC_MIN   0
#define ADC_MAX 4095

const int         SAMPLE_WINDOW = 50;
const long        SEND_INTERVAL = 1000;

float         currentDB    = 0.0f;
int           displayedDB  = 0;
unsigned long lastSendTime = 0;
unsigned long lastHighTime = 0;

float adcToDecibels(int raw) {
  return constrain(map(raw, ADC_MIN, ADC_MAX, DB_MIN, DB_MAX), DB_MIN, DB_MAX);
}

String getStatus(float db) {
  if (db < 100) return "SAFE";
  if (db < 200) return "MODERATE";
  if (db < 300) return "LOUD";
  if (db < 400) return "VERY LOUD";
  return "DANGER!";
}

void updateLEDs(float db) {
  digitalWrite(LED_GREEN, db < 200  ? HIGH : LOW);
  digitalWrite(LED_RED,   db >= 200 ? HIGH : LOW);
}

void countToValue(int target) {
  if (target > displayedDB) {
    lastHighTime = millis();
    while (displayedDB < target) {
      displayedDB++;
      char buf[17];
      snprintf(buf, sizeof(buf), "Noise: %-3d dB   ", displayedDB);
      lcdSetCursor(0, 0);
      lcdPrint(String(buf));
      delay(COUNTER_STEP_MS);
    }
    delay(COUNTER_HOLD_MS);

  } else if (target == displayedDB) {
    lastHighTime = millis();

  } else {
    if (displayedDB > 0 &&
        millis() - lastHighTime >= (unsigned long)RESET_SECONDS * 1000UL) {
      displayedDB = 0;
      char buf[17];
      snprintf(buf, sizeof(buf), "Noise: %-3d dB   ", displayedDB);
      lcdSetCursor(0, 0);
      lcdPrint(String(buf));
      lastHighTime = millis();
    }
  }
}

void measureAndSend() {
  int signalMax = 0, signalMin = ADC_MAX;
  unsigned long start = millis();

  while (millis() - start < SAMPLE_WINDOW) {
    int s = analogRead(SOUND_ANALOG_PIN);
    if (s > signalMax) signalMax = s;
    if (s < signalMin) signalMin = s;
  }

  int   p2p   = signalMax - signalMin;
  currentDB   = adcToDecibels(p2p);
  String stat = getStatus(currentDB);

  updateLEDs(currentDB);

  String line2 = "St:" + stat;
  while (line2.length() < LCD_COLS) line2 += ' ';
  lcdSetCursor(0, 1);
  lcdPrint(line2.substring(0, LCD_COLS));

  countToValue((int)currentDB);
}

void setup() {
  pinMode(LED_GREEN, OUTPUT);
  pinMode(LED_RED,   OUTPUT);

  analogReadResolution(12);

  Wire.begin();
  lcdInit();
  lcdSetCursor(0, 0); lcdPrint("Noise Monitor");
  lcdSetCursor(0, 1); lcdPrint("Starting...");
  delay(SPLASH_SECONDS * 1000);

  lcdClear();
}

void loop() {
  unsigned long now = millis();
  if (now - lastSendTime >= SEND_INTERVAL) {
    lastSendTime = now;
    measureAndSend();
  }
}
