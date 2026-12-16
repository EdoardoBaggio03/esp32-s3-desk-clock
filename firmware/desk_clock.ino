/*
 * ESP32-S3 Smart Desk-Clock (MAINFRAME)
 * Minimal Braun-inspired Wi-Fi NTP Clock, Pomodoro Timer & Climate Monitor
 *
 * Copyright (c) 2026 Edoardo Baggio — Licensed under the MIT License
 *
 * Required Libraries (see firmware/wokwi/libraries.txt):
 *   - Adafruit GFX Library
 *   - Adafruit ILI9341
 *   - DHT sensor library
 *   - Adafruit Unified Sensor
 */

#include <Arduino.h>
#include <SPI.h>
#include <WiFi.h>
#include <time.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ILI9341.h>
#include <DHT.h>

// Set to true when testing on Wokwi simulator; set to false for physical hardware
#define WOKWI_SIM false

#if WOKWI_SIM
  #define WIFI_SSID "Wokwi-GUEST"
  #define WIFI_PASS ""
#else
  #include "secrets.h"
#endif

// ---------------------------------------------------------------------------
// ESP32-S3 Definitive Pinout (avoids strapping, USB 19/20, Flash/PSRAM 26-37)
// ---------------------------------------------------------------------------
#define TFT_CS      10
#define TFT_RST     9
#define TFT_DC      8
#define TFT_MOSI    11
#define TFT_SCK     12
#define TFT_MISO    13
#define TFT_LED     14

#define ENC_CLK     15
#define ENC_DT      16
#define ENC_SW      17

#define DHT_PIN     5
#define DHT_TYPE    DHT22

#define LDR_PIN     4
#define TOUCH_PIN   6
#define BUZZER_PIN  7
#define LED_PIN     18  // WS2812B DIN (via 330 ohm resistor, 5V VBUS power)

// NTP & Timezone (Central European Time with automatic DST)
static const char* NTP_SERVER = "pool.ntp.org";
static const char* TZ_INFO    = "CET-1CEST,M3.5.0,M10.5.0/3";

// ---------------------------------------------------------------------------
// Color Palettes (RGB565) — Braun Cream Light Mode & Minimal Dark Mode
// ---------------------------------------------------------------------------
struct Theme {
  uint16_t bg;
  uint16_t card;
  uint16_t textPrimary;
  uint16_t textMuted;
  uint16_t accent;
  uint16_t border;
};

static const Theme THEME_LIGHT = {
  0xF79E, // #F5F2EB warm cream background
  0xEF3C, // #EAE6DF subtle card fill
  0x18E3, // #1C1C1C charcoal primary text
  0x7BEF, // #7A7A7A muted gray text
  0xD343, // #D46818 Braun warm orange accent
  0xCE59  // #CCC8C0 soft divider
};

static const Theme THEME_DARK = {
  0x10A2, // #121416 deep matte charcoal
  0x1904, // #1C2024 elevated card
  0xF79E, // #F5F2EB warm off-white text
  0x8C71, // #8C8E90 muted gray text
  0xFD20, // #FFA500 warm amber accent
  0x31A6  // #32363A subtle divider
};

// ---------------------------------------------------------------------------
// Globals
// ---------------------------------------------------------------------------
SPIClass tftSPI(FSPI);
Adafruit_ILI9341 tft(&tftSPI, TFT_DC, TFT_CS, TFT_RST);
DHT dht(DHT_PIN, DHT_TYPE);

enum Screen : uint8_t {
  SCREEN_HOME = 0,
  SCREEN_POMODORO = 1,
  SCREEN_CLIMATE = 2,
  SCREEN_COUNT = 3
};

Screen currentScreen = SCREEN_HOME;
bool darkMode = false;
bool needsFullRedraw = true;

// Sensor state
float tempC = NAN;
float humPct = NAN;
unsigned long lastDhtMs = 0;

// Clock state
int lastRenderedMinute = -1;
unsigned long lastClockTickMs = 0;

// Pomodoro state
int pomoMinutes = 25;
int pomoRemainingSec = 25 * 60;
bool pomoRunning = false;
unsigned long lastPomoTickMs = 0;

// Input state
int lastClkState = HIGH;
bool lastTouchState = false;
unsigned long lastTouchMs = 0;
unsigned long btnDownMs = 0;
bool btnHeldHandled = false;

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------
const Theme& activeTheme() {
  return darkMode ? THEME_DARK : THEME_LIGHT;
}

void beep(uint16_t freq, uint16_t durationMs) {
  tone(BUZZER_PIN, freq, durationMs);
}

void alarmChime() {
  for (int i = 0; i < 3; i++) {
    tone(BUZZER_PIN, 1760, 140);
    delay(190);
    tone(BUZZER_PIN, 2093, 180);
    delay(260);
  }
  noTone(BUZZER_PIN);
}

void readSensors() {
  float t = dht.readTemperature();
  float h = dht.readHumidity();
  if (!isnan(t)) tempC = t;
  if (!isnan(h)) humPct = h;
}

void drawHeader(const char* title) {
  const Theme& th = activeTheme();
  tft.fillRect(0, 0, 320, 34, th.bg);
  tft.setTextColor(th.textMuted, th.bg);
  tft.setTextSize(1);
  tft.setCursor(16, 12);
  tft.print(title);

  // Page dots (3 screens)
  for (int i = 0; i < SCREEN_COUNT; i++) {
    int cx = 148 + i * 12;
    if (i == currentScreen) {
      tft.fillCircle(cx, 16, 3, th.accent);
    } else {
      tft.drawCircle(cx, 16, 3, th.border);
    }
  }

  // Wi-Fi status indicator
  bool wifiOk = (WiFi.status() == WL_CONNECTED);
  tft.setCursor(262, 12);
  tft.setTextColor(wifiOk ? th.textMuted : th.accent, th.bg);
  tft.print(wifiOk ? "WI-FI" : "OFFLN");
  tft.drawFastHLine(16, 33, 288, th.border);
}

// ---------------------------------------------------------------------------
// Screen 1: Home (Time, Date, Live Temp & Humidity)
// ---------------------------------------------------------------------------
void renderHome(bool full) {
  const Theme& th = activeTheme();
  if (full) {
    tft.fillScreen(th.bg);
    drawHeader("HOME");
  }

  struct tm timeinfo;
  bool hasTime = getLocalTime(&timeinfo, 10);

  char timeBuf[16] = "--:--";
  char dateBuf[32] = "SYNCING NTP...";
  if (hasTime) {
    strftime(timeBuf, sizeof(timeBuf), "%H:%M", &timeinfo);
    strftime(dateBuf, sizeof(dateBuf), "%a %d %b %Y", &timeinfo);
  }

  // Large Time
  tft.fillRect(16, 52, 288, 76, th.bg);
  tft.setTextColor(th.textPrimary, th.bg);
  tft.setTextSize(7);
  tft.setCursor(52, 62);
  tft.print(timeBuf);

  // Date
  tft.fillRect(16, 132, 288, 24, th.bg);
  tft.setTextColor(th.textMuted, th.bg);
  tft.setTextSize(2);
  tft.setCursor(54, 136);
  tft.print(dateBuf);

  // Bottom Climate Bar
  tft.fillRoundRect(16, 174, 288, 48, 8, th.card);
  tft.setTextSize(2);
  tft.setTextColor(th.textPrimary, th.card);

  tft.setCursor(32, 191);
  if (!isnan(tempC)) {
    tft.printf("%.1f C", tempC);
  } else {
    tft.print("--.- C");
  }

  tft.setCursor(184, 191);
  if (!isnan(humPct)) {
    tft.printf("%.0f%% RH", humPct);
  } else {
    tft.print("--% RH");
  }
}

// ---------------------------------------------------------------------------
// Screen 2: Pomodoro Focus Timer
// ---------------------------------------------------------------------------
void renderPomodoro(bool full) {
  const Theme& th = activeTheme();
  if (full) {
    tft.fillScreen(th.bg);
    drawHeader("POMODORO");
  }

  int mins = pomoRemainingSec / 60;
  int secs = pomoRemainingSec % 60;
  char buf[16];
  snprintf(buf, sizeof(buf), "%02d:%02d", mins, secs);

  tft.fillRect(16, 62, 288, 74, th.bg);
  tft.setTextColor(pomoRunning ? th.accent : th.textPrimary, th.bg);
  tft.setTextSize(7);
  tft.setCursor(52, 70);
  tft.print(buf);

  // Progress bar
  int totalSec = pomoMinutes * 60;
  float ratio = (totalSec > 0) ? (1.0f - (float)pomoRemainingSec / (float)totalSec) : 0.0f;
  int barW = (int)(264.0f * constrain(ratio, 0.0f, 1.0f));
  tft.fillRoundRect(28, 152, 264, 10, 5, th.card);
  if (barW > 4) {
    tft.fillRoundRect(28, 152, barW, 10, 5, th.accent);
  }

  // Status hint
  tft.fillRect(16, 178, 288, 40, th.bg);
  tft.setTextSize(2);
  tft.setTextColor(th.textMuted, th.bg);
  tft.setCursor(36, 186);
  tft.print(pomoRunning ? "CLICK: PAUSE" : "TURN: +/-5m  CLICK: GO");
}

// ---------------------------------------------------------------------------
// Screen 3: Environment / Climate Cards
// ---------------------------------------------------------------------------
void renderClimate(bool full) {
  const Theme& th = activeTheme();
  if (full) {
    tft.fillScreen(th.bg);
    drawHeader("CLIMATE");
  }

  // Temperature card
  tft.fillRoundRect(16, 48, 138, 106, 10, th.card);
  tft.setTextSize(1);
  tft.setTextColor(th.textMuted, th.card);
  tft.setCursor(28, 60);
  tft.print("TEMPERATURE");
  tft.setTextSize(3);
  tft.setTextColor(th.textPrimary, th.card);
  tft.setCursor(26, 94);
  if (!isnan(tempC)) tft.printf("%.1fC", tempC);
  else tft.print("--.-C");

  // Humidity card
  tft.fillRoundRect(166, 48, 138, 106, 10, th.card);
  tft.setTextSize(1);
  tft.setTextColor(th.textMuted, th.card);
  tft.setCursor(178, 60);
  tft.print("HUMIDITY");
  tft.setTextSize(3);
  tft.setTextColor(th.textPrimary, th.card);
  tft.setCursor(184, 94);
  if (!isnan(humPct)) tft.printf("%.0f%%", humPct);
  else tft.print("--%");

  // Comfort indicator card
  const char* comfort = "MEASURING...";
  if (!isnan(tempC) && !isnan(humPct)) {
    if (tempC >= 19.0f && tempC <= 24.5f && humPct >= 35.0f && humPct <= 60.0f) {
      comfort = "COMFORT: OPTIMAL";
    } else if (humPct < 35.0f) {
      comfort = "COMFORT: DRY AIR";
    } else if (humPct > 60.0f) {
      comfort = "COMFORT: HUMID";
    } else {
      comfort = "COMFORT: MODERATE";
    }
  }
  tft.fillRoundRect(16, 168, 288, 52, 10, th.card);
  tft.setTextSize(2);
  tft.setTextColor(th.accent, th.card);
  tft.setCursor(32, 186);
  tft.print(comfort);
}

void renderCurrentScreen(bool full) {
  switch (currentScreen) {
    case SCREEN_HOME:     renderHome(full);     break;
    case SCREEN_POMODORO: renderPomodoro(full); break;
    case SCREEN_CLIMATE:  renderClimate(full);  break;
    default: break;
  }
}

// ---------------------------------------------------------------------------
// Input Handling
// ---------------------------------------------------------------------------
void handleEncoder() {
  int clk = digitalRead(ENC_CLK);
  if (clk != lastClkState && clk == LOW) {
    int dir = (digitalRead(ENC_DT) != clk) ? 1 : -1;
    beep(1200, 12);

    if (currentScreen == SCREEN_POMODORO && !pomoRunning) {
      pomoMinutes = constrain(pomoMinutes + dir * 5, 5, 60);
      pomoRemainingSec = pomoMinutes * 60;
      renderPomodoro(false);
    } else {
      int next = ((int)currentScreen + dir + SCREEN_COUNT) % SCREEN_COUNT;
      currentScreen = (Screen)next;
      needsFullRedraw = true;
    }
  }
  lastClkState = clk;

  // Encoder push button: short click = start/pause Pomodoro, long press = reset
  bool pressed = (digitalRead(ENC_SW) == LOW);
  if (pressed && btnDownMs == 0) {
    btnDownMs = millis();
    btnHeldHandled = false;
  } else if (pressed && !btnHeldHandled && (millis() - btnDownMs > 800)) {
    btnHeldHandled = true;
    if (currentScreen == SCREEN_POMODORO) {
      pomoRunning = false;
      pomoRemainingSec = pomoMinutes * 60;
      beep(880, 60);
      renderPomodoro(false);
    }
  } else if (!pressed && btnDownMs > 0) {
    unsigned long held = millis() - btnDownMs;
    btnDownMs = 0;
    if (!btnHeldHandled && held > 35) {
      if (currentScreen == SCREEN_POMODORO) {
        pomoRunning = !pomoRunning;
        lastPomoTickMs = millis();
        beep(pomoRunning ? 1600 : 1000, 30);
        renderPomodoro(false);
      } else {
        currentScreen = (Screen)(((int)currentScreen + 1) % SCREEN_COUNT);
        beep(1400, 20);
        needsFullRedraw = true;
      }
    }
  }
}

void handleTouch() {
  bool touched = (digitalRead(TOUCH_PIN) == HIGH);
  if (touched && !lastTouchState && (millis() - lastTouchMs > 300)) {
    lastTouchMs = millis();
    darkMode = !darkMode;
    beep(darkMode ? 900 : 1500, 25);
    needsFullRedraw = true;
  }
  lastTouchState = touched;
}

// ---------------------------------------------------------------------------
// Setup & Main Loop
// ---------------------------------------------------------------------------
void setup() {
  Serial.begin(115200);

  pinMode(TFT_LED, OUTPUT);
  digitalWrite(TFT_LED, HIGH);

  pinMode(ENC_CLK, INPUT_PULLUP);
  pinMode(ENC_DT, INPUT_PULLUP);
  pinMode(ENC_SW, INPUT_PULLUP);
  pinMode(TOUCH_PIN, INPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(LDR_PIN, INPUT);

  lastClkState = digitalRead(ENC_CLK);

  tftSPI.begin(TFT_SCK, TFT_MISO, TFT_MOSI, TFT_CS);
  tft.begin();
  tft.setRotation(1); // Landscape 320x240

  dht.begin();
  readSensors();

  // Connect Wi-Fi & configure NTP
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  configTzTime(TZ_INFO, NTP_SERVER);

  renderCurrentScreen(true);
  needsFullRedraw = false;
}

void loop() {
  handleEncoder();
  handleTouch();

  unsigned long now = millis();

  // Refresh DHT22 every 5 seconds
  if (now - lastDhtMs >= 5000) {
    lastDhtMs = now;
    readSensors();
    if (currentScreen == SCREEN_HOME || currentScreen == SCREEN_CLIMATE) {
      renderCurrentScreen(false);
    }
  }

  // Update Home clock when minute changes
  if (currentScreen == SCREEN_HOME && (now - lastClockTickMs >= 1000)) {
    lastClockTickMs = now;
    struct tm timeinfo;
    if (getLocalTime(&timeinfo, 10) && timeinfo.tm_min != lastRenderedMinute) {
      lastRenderedMinute = timeinfo.tm_min;
      renderHome(false);
    }
  }

  // Tick Pomodoro countdown every second
  if (pomoRunning && (now - lastPomoTickMs >= 1000)) {
    lastPomoTickMs = now;
    if (pomoRemainingSec > 0) {
      pomoRemainingSec--;
      if (currentScreen == SCREEN_POMODORO) {
        renderPomodoro(false);
      }
    } else {
      pomoRunning = false;
      pomoRemainingSec = pomoMinutes * 60;
      alarmChime();
      if (currentScreen == SCREEN_POMODORO) {
        renderPomodoro(false);
      }
    }
  }

  if (needsFullRedraw) {
    needsFullRedraw = false;
    renderCurrentScreen(true);
  }
}
