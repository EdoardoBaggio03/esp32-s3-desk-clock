#include <WiFi.h>
#include <time.h>
#include <math.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <DHT.h>
#include <Adafruit_NeoPixel.h>

#include "config_manager.h"
#include "speedtest_service.h"
#include "stats_logger.h"
#include "weather_service.h"
#include "webhook_service.h"
#include "web_portal.h"
#include "ui_theme.h"
#include "ui_screens.h"

struct ToneStep;

// ==========================================
// 1. CONFIGURAZIONE FUSO ORARIO & SENSORI
// ==========================================
static const char* const TZ_INFO = "CET-1CEST,M3.5.0,M10.5.0/3";

// Se coprendo l'LDR lo schermo si schiarisce invece di scurirsi, metti 'true'
#define LDR_INVERT   false
// Il modulo TTP223 standard ha uscita attiva HIGH al tocco (metti false se invertito)
#define TOUCH_ACTIVE HIGH

// ==========================================
// 2. PINOUT DEFINITIVO ESP32-S3 (NON MODIFICARE)
// ==========================================
#define TFT_CS     10
#define TFT_RST    9
#define TFT_DC     8
#define TFT_MOSI   11
#define TFT_SCK    12
#define TFT_MISO   13
#define TFT_LED    14

#define ENC_CLK    15
#define ENC_DT     16
#define ENC_SW     17

#define LDR_PIN    3   // ADC1_CH2
#define TOUCH_PIN  4   // Sensore capacitivo superiore TTP223
#define DHT_PIN    5
#define DHT_TYPE   DHT22
#define LED_PIN    7   // WS2812B DIN (con resistenza 330 Ohm)
#define BUZZER_PIN 21  // Buzzer passivo

// Striscia perimetrale da 14 LED WS2812B totali
#define NUM_LEDS   14

// ==========================================
// 3. OGGETTI HARDWARE & SERVIZI
// ==========================================
Adafruit_ST7789 tft = Adafruit_ST7789(TFT_CS, TFT_DC, TFT_RST);
DHT dht(DHT_PIN, DHT_TYPE);
Adafruit_NeoPixel strip(NUM_LEDS, LED_PIN, NEO_GRB + NEO_KHZ800);

ConfigManager configMgr;
AppConfig appCfg;
StatsLogger statsLogger;
WebhookService webhookSvc;
WeatherService weatherSvc;
SpeedtestService speedtestSvc;
WebPortal webPortal;
UiRenderer ui;
History24h history24h;

// ==========================================
// 4. STATO APPLICAZIONE
// ==========================================
UiState uiState;
UiState prevUiState;
bool needsFullRedraw = true;

// Temporizzazioni non bloccanti (unsigned long per rollover sicuro a 49.7 giorni)
unsigned long lastDhtRead = 0;
unsigned long lastLdrRead = 0;
unsigned long lastLedAnim = 0;
unsigned long lastClockPoll = 0;
unsigned long lastPomoTick = 0;
unsigned long lastWifiCheck = 0;
unsigned long lastHistorySample = 0;
unsigned long lastBreathAnim = 0;
bool firstHistoryPushed = false;

uint16_t currentFullYear = 2026;
float windDownProgress = 0.0f;
uint8_t lastNonOffLedPreset = LED_PRESET_WARM_BRAUN;

// Stato animazione Box Breathing (4-4-4-4 = 4000 ms per fase)
unsigned long breathPhaseStartMs = 0;
unsigned long breathPausedElapsedMs = 0;

int smoothLdr = 2000;
uint16_t rainbowHue = 0;

// Sveglia attiva (alba graduale + melodia)
bool alarmRinging = false;
unsigned long alarmStartMs = 0;
unsigned long lastAlarmMelodyMs = 0;
int lastAlarmTriggerMinuteOfDay = -1;

// Encoder & Gestione Click / Doppio Click / Pressione Lunga
int lastEncClk = HIGH;
unsigned long lastEncMs = 0;
bool btnPressed = false;
bool longPressHandled = false;
unsigned long btnDownTime = 0;
int clickCount = 0;
unsigned long lastReleaseTime = 0;

// Sensore Touch TTP223 su GPIO 4 (Tocco breve = Tema, Tocco lungo = Lampada LED, Sveglia = Stop)
bool touchPressed = false;
bool touchLongHandled = false;
bool touchDismissedAlarm = false;
unsigned long touchDownTime = 0;

// ==========================================
// 5. AUDIO NON BLOCCANTE (BUZZER)
// ==========================================
struct ToneStep {
  uint16_t freq;
  uint16_t durMs;
  uint16_t gapMs;
};

static const ToneStep TONE_CLICK[]   = {{2400, 15, 0}};
static const ToneStep TONE_CONFIRM[] = {{1800, 35, 10}, {2600, 50, 0}};
static const ToneStep TONE_POMO[]    = {{2000, 140, 70}, {2000, 140, 70}, {2400, 220, 0}};
static const ToneStep TONE_WAKEUP[]  = {
  {1047, 130, 50}, {1319, 130, 50}, {1568, 160, 70}, {2093, 240, 0}
};

const ToneStep* activeSeq = nullptr;
uint8_t activeSeqLen = 0;
uint8_t activeSeqIdx = 0;
unsigned long activeStepStart = 0;

void startToneSeq(const ToneStep* seq, uint8_t len, unsigned long now, bool forceAudio) {
  if (!forceAudio) {
    if (!appCfg.buzzerEnabled || uiState.nightActive) return;
  }
  activeSeq = seq;
  activeSeqLen = len;
  activeSeqIdx = 0;
  activeStepStart = now;
  if (len > 0 && seq[0].freq > 0) {
    tone(BUZZER_PIN, seq[0].freq, seq[0].durMs);
  }
}

void stopBuzzer() {
  activeSeq = nullptr;
  activeSeqLen = 0;
  noTone(BUZZER_PIN);
}

void updateBuzzer(unsigned long now) {
  if (!activeSeq || activeSeqIdx >= activeSeqLen) return;
  const unsigned long stepTotal = (unsigned long)activeSeq[activeSeqIdx].durMs +
                                  (unsigned long)activeSeq[activeSeqIdx].gapMs;
  if (now - activeStepStart >= stepTotal) {
    activeSeqIdx++;
    if (activeSeqIdx < activeSeqLen) {
      activeStepStart = now;
      if (activeSeq[activeSeqIdx].freq > 0) {
        tone(BUZZER_PIN, activeSeq[activeSeqIdx].freq, activeSeq[activeSeqIdx].durMs);
      }
    } else {
      activeSeq = nullptr;
      activeSeqLen = 0;
    }
  }
}

inline void beepClick(unsigned long now)    { startToneSeq(TONE_CLICK, 1, now, false); }
inline void beepConfirm(unsigned long now)  { startToneSeq(TONE_CONFIRM, 2, now, false); }
inline void beepPomoDone(unsigned long now) { startToneSeq(TONE_POMO, 3, now, false); }

// ==========================================
// 6. SINCRONIZZAZIONE STATO UI <-> CONFIG
// ==========================================
void syncUiFromConfig() {
  if (appCfg.ledPreset != LED_PRESET_OFF && appCfg.ledPreset < LED_PRESET_COUNT) {
    lastNonOffLedPreset = appCfg.ledPreset;
  }
  uiState.darkMode       = appCfg.darkMode;
  uiState.buzzerEnabled  = appCfg.buzzerEnabled;
  uiState.autoBrightness = appCfg.autoBrightness;
  uiState.tftRotation    = appCfg.tftRotation;
  uiState.ledPreset      = appCfg.ledPreset;
  uiState.ledBrightness  = appCfg.ledBrightness;
  uiState.ledCustomR     = appCfg.ledCustomR;
  uiState.ledCustomG     = appCfg.ledCustomG;
  uiState.ledCustomB     = appCfg.ledCustomB;
  uiState.alarmEnabled   = appCfg.alarmEnabled;
  uiState.alarmHour      = appCfg.alarmHour;
  uiState.alarmMinute    = appCfg.alarmMinute;
  uiState.pomoMinutes    = appCfg.pomoMinutes;
  strncpy(uiState.weatherCity, appCfg.weatherCity, sizeof(uiState.weatherCity) - 1);
  uiState.weatherCity[sizeof(uiState.weatherCity) - 1] = '\0';
}

void updateIpString() {
  IPAddress ip = webPortal.isApMode() ? WiFi.softAPIP() : WiFi.localIP();
  snprintf(uiState.ipStr, sizeof(uiState.ipStr), "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
}

void fireWebhookIfEnabled(bool flagEnabled, const char* eventName, int valInt) {
  if (flagEnabled && appCfg.webhookUrl[0] != '\0') {
    webhookSvc.trigger(appCfg.webhookUrl, eventName, valInt,
                       uiState.sensorValid, uiState.tempC, uiState.humPct);
  }
}

// ==========================================
// 7. BACKLIGHT & 14 LED WS2812B (PRESET + WIND-DOWN + BREATH + ALBA)
// ==========================================
void flushAllPhysicalLedsOnBoot() {
  // Invia un reset completo a 24 pixel all'avvio per spegnere eventuali LED residui sulla striscia
  Adafruit_NeoPixel cleaner(24, LED_PIN, NEO_GRB + NEO_KHZ800);
  cleaner.begin();
  cleaner.clear();
  cleaner.show();
  delay(5);
}

void updateBacklight() {
  int raw = analogRead(LDR_PIN);
  if (LDR_INVERT) raw = 4095 - raw;
  smoothLdr = (smoothLdr * 7 + raw * 3) / 10;

  int tftBri;
  if (appCfg.autoBrightness) {
    const int clampedLdr = constrain(smoothLdr, 300, 3600);
    tftBri = map(clampedLdr, 300, 3600, 45, 255);
  } else {
    tftBri = appCfg.manualBrightness;
  }
  if (uiState.nightActive && !alarmRinging && tftBri > 55) {
    tftBri = 55;
  }
  analogWrite(TFT_LED, tftBri);
}

void getBasePresetRgb(uint8_t& r, uint8_t& g, uint8_t& b) {
  if (uiState.pomoRunning && appCfg.ledPreset == LED_PRESET_WARM_BRAUN) {
    r = 255; g = 95; b = 15;
    return;
  }
  switch (appCfg.ledPreset) {
    case LED_PRESET_WARM_BRAUN:   r = 255; g = 175; b = 80;  break;
    case LED_PRESET_FOCUS_ORANGE: r = 255; g = 95;  b = 15;  break;
    case LED_PRESET_RELAX_BLUE:   r = 50;  g = 140; b = 255; break;
    case LED_PRESET_CUSTOM_WEB:
      r = appCfg.ledCustomR; g = appCfg.ledCustomG; b = appCfg.ledCustomB;
      break;
    default:
      r = 255; g = 175; b = 80;
      break;
  }
}

void updateLeds(unsigned long now) {
  // 1. Priorità massima: Effetto alba graduale durante la sveglia (60s)
  if (alarmRinging) {
    const unsigned long elapsed = now - alarmStartMs;
    float prog = (float)elapsed / 60000.0f;
    if (prog > 1.0f) prog = 1.0f;

    const uint8_t bri = (uint8_t)(25.0f + prog * 220.0f);
    const uint8_t r = 255;
    const uint8_t g = (uint8_t)(45.0f + prog * 175.0f);
    const uint8_t b = (uint8_t)(prog * 140.0f);

    strip.setBrightness(bri);
    const uint32_t col = strip.Color(r, g, b);
    for (int i = 0; i < NUM_LEDS; i++) strip.setPixelColor(i, col);
    strip.show();
    return;
  }

  // 2. Sincronizzazione respiro caldo durante vista Box Breathing (4-4-4-4)
  if (uiState.subPage == SUB_BREATH && uiState.breathRunning) {
    const float norm = (float)uiState.breathStep / 100.0f;
    const uint8_t bri = (uint8_t)(16.0f + norm * 145.0f);
    const uint8_t r = 255;
    const uint8_t g = (uint8_t)(75.0f + norm * 95.0f);
    const uint8_t b = (uint8_t)(15.0f + norm * 45.0f);
    strip.setBrightness(bri);
    const uint32_t col = strip.Color(r, g, b);
    for (int i = 0; i < NUM_LEDS; i++) strip.setPixelColor(i, col);
    strip.show();
    return;
  }

  // 3. Modalità Notte o preset Spento -> tutti i 14 LED spenti
  if (uiState.nightActive || appCfg.ledPreset == LED_PRESET_OFF) {
    strip.setBrightness(0);
    strip.clear();
    strip.show();
    return;
  }

  uint8_t bri = appCfg.ledBrightness;
  if (appCfg.autoBrightness) {
    const int clampedLdr = constrain(smoothLdr, 300, 3600);
    const int scale = map(clampedLdr, 300, 3600, 35, 100);
    bri = (uint8_t)((bri * scale) / 100);
    if (bri < 8) bri = 8;
  }
  if (appCfg.darkMode && bri > 90) {
    bri = 90;
  }

  // 4. Wind-Down Mode (30 min prima della Modalità Notte)
  if (windDownProgress > 0.0f) {
    uint8_t baseR, baseG, baseB;
    getBasePresetRgb(baseR, baseG, baseB);
    const float p = windDownProgress;
    const uint8_t r = (uint8_t)((float)baseR + (255.0f - (float)baseR) * p);
    const uint8_t g = (uint8_t)((float)baseG + (60.0f  - (float)baseG) * p);
    const uint8_t b = (uint8_t)((float)baseB + (10.0f  - (float)baseB) * p);

    uint8_t wdBri = (uint8_t)((float)bri * (1.0f - p));
    if (wdBri < 2 && p < 0.98f) wdBri = 2;

    strip.setBrightness(wdBri);
    const uint32_t col = strip.Color(r, g, b);
    for (int i = 0; i < NUM_LEDS; i++) strip.setPixelColor(i, col);
    strip.show();
    return;
  }

  // 5. Funzionamento ordinario dei preset su tutti i 14 LED
  strip.setBrightness(bri);

  if (appCfg.ledPreset == LED_PRESET_RAINBOW) {
    rainbowHue += 384;
    for (int i = 0; i < NUM_LEDS; i++) {
      const uint16_t h = rainbowHue + (uint16_t)((uint32_t)i * 65536UL / NUM_LEDS);
      strip.setPixelColor(i, strip.gamma32(strip.ColorHSV(h, 230, 255)));
    }
  } else {
    uint8_t r, g, b;
    getBasePresetRgb(r, g, b);
    const uint32_t col = strip.Color(r, g, b);
    for (int i = 0; i < NUM_LEDS; i++) strip.setPixelColor(i, col);
  }
  strip.show();
}

// ==========================================
// 8. BOX BREATHING (4-4-4-4)
// ==========================================
void startBoxBreathing(unsigned long now) {
  uiState.subPage = SUB_BREATH;
  uiState.subCursor = 0;
  uiState.subEditing = false;
  uiState.breathRunning = true;
  uiState.breathPhase = 0;
  uiState.breathSecLeft = 4;
  uiState.breathStep = 0;
  breathPhaseStartMs = now;
  breathPausedElapsedMs = 0;
  updateLeds(now);
}

void toggleBoxBreathingPause(unsigned long now) {
  if (uiState.breathRunning) {
    breathPausedElapsedMs = now - breathPhaseStartMs;
    if (breathPausedElapsedMs >= 4000UL) breathPausedElapsedMs = 0;
    uiState.breathRunning = false;
  } else {
    breathPhaseStartMs = now - breathPausedElapsedMs;
    uiState.breathRunning = true;
  }
  updateLeds(now);
}

void updateBoxBreathing(unsigned long now) {
  if (uiState.subPage != SUB_BREATH || !uiState.breathRunning) return;

  unsigned long elapsed = now - breathPhaseStartMs;
  while (elapsed >= 4000UL) {
    breathPhaseStartMs += 4000UL;
    elapsed = now - breathPhaseStartMs;
    uiState.breathPhase = (uint8_t)((uiState.breathPhase + 1) & 3);
  }

  const float t = (float)elapsed / 4000.0f;
  const float ease = 0.5f - 0.5f * cosf(3.14159265f * t);

  switch (uiState.breathPhase) {
    case 0: uiState.breathStep = (uint8_t)(ease * 100.0f + 0.5f); break;
    case 1: uiState.breathStep = 100; break;
    case 2: uiState.breathStep = (uint8_t)((1.0f - ease) * 100.0f + 0.5f); break;
    default: uiState.breathStep = 0; break;
  }

  uint8_t secLeft = (uint8_t)(4UL - (elapsed / 1000UL));
  if (secLeft < 1) secLeft = 1;
  if (secLeft > 4) secLeft = 4;
  uiState.breathSecLeft = secLeft;
}

// ==========================================
// 9. ORA, SVEGLIA, NOTTE E WIND-DOWN
// ==========================================
void stopAlarm() {
  if (!alarmRinging) return;
  alarmRinging = false;
  uiState.alarmRinging = false;
  stopBuzzer();
}

void pollClockAndAlarm(unsigned long now) {
  struct tm timeinfo;
  if (getLocalTime(&timeinfo, 0)) {
    uiState.hasValidTime = true;
    currentFullYear = (uint16_t)(timeinfo.tm_year + 1900);
    uiState.hour   = (uint8_t)timeinfo.tm_hour;
    uiState.minute = (uint8_t)timeinfo.tm_min;
    uiState.second = (uint8_t)timeinfo.tm_sec;
    uiState.wday   = (uint8_t)timeinfo.tm_wday;
    uiState.mday   = (uint8_t)timeinfo.tm_mday;
    uiState.mon    = (uint8_t)timeinfo.tm_mon;

    uiState.nightActive = ConfigManager::isInNightWindow(appCfg, uiState.hour);
    windDownProgress = ConfigManager::calcWindDownProgress(
        appCfg, true, uiState.hour, uiState.minute, uiState.second);
    uiState.windDownActive = (windDownProgress > 0.0f);

    const int minOfDay = (int)uiState.hour * 60 + (int)uiState.minute;
    if (appCfg.alarmEnabled && !alarmRinging &&
        uiState.hour == appCfg.alarmHour && uiState.minute == appCfg.alarmMinute &&
        lastAlarmTriggerMinuteOfDay != minOfDay) {
      lastAlarmTriggerMinuteOfDay = minOfDay;
      alarmRinging = true;
      uiState.alarmRinging = true;
      alarmStartMs = now;
      lastAlarmMelodyMs = now;
      startToneSeq(TONE_WAKEUP, 4, now, true);
      fireWebhookIfEnabled(appCfg.whAlarmStart, "alarm_start",
                           (int)uiState.hour * 100 + (int)uiState.minute);
    }
  } else {
    uiState.hasValidTime = false;
    uiState.second = (uint8_t)((now / 1000UL) % 60UL);
    uiState.nightActive = false;
    windDownProgress = 0.0f;
    uiState.windDownActive = false;
  }

  if (alarmRinging) {
    if (now - alarmStartMs >= 300000UL) {
      stopAlarm();
    } else if (now - lastAlarmMelodyMs >= 2400UL) {
      lastAlarmMelodyMs = now;
      startToneSeq(TONE_WAKEUP, 4, now, true);
    }
  }
}

// ==========================================
// 10. INPUT ENCODER + SENSORE TOUCH TTP223 (GPIO 4)
// ==========================================
void exitSubPage(unsigned long now) {
  uiState.breathRunning = false;
  uiState.subPage = SUB_NONE;
  uiState.subEditing = false;
  uiState.subCursor = 0;
  uiState.page = PAGE_MENU;
  updateLeds(now);
  beepClick(now);
}

void handleRotate(int dir, unsigned long now) {
  if (alarmRinging) {
    stopAlarm();
    return;
  }

  beepClick(now);

  // --- A) DENTRO UNA PAGINA SECONDARIA ---
  if (uiState.subPage != SUB_NONE) {
    switch (uiState.subPage) {
      case SUB_LED:
        if (uiState.subEditing) {
          if (uiState.subCursor == 0) {
            appCfg.ledPreset = (uint8_t)(((int)appCfg.ledPreset + dir + LED_PRESET_COUNT) % LED_PRESET_COUNT);
          } else if (uiState.subCursor == 1) {
            const int nb = (int)appCfg.ledBrightness + dir * 15;
            appCfg.ledBrightness = (uint8_t)constrain(nb, 10, 255);
          }
          syncUiFromConfig();
          updateLeds(now);
        } else {
          uiState.subCursor = (uint8_t)(((int)uiState.subCursor + dir + 3) % 3);
        }
        break;

      case SUB_ALARM:
        if (uiState.subEditing) {
          if (uiState.subCursor == 1) {
            appCfg.alarmHour = (uint8_t)(((int)appCfg.alarmHour + dir + 24) % 24);
          } else if (uiState.subCursor == 2) {
            appCfg.alarmMinute = (uint8_t)(((int)appCfg.alarmMinute + dir + 60) % 60);
          }
          syncUiFromConfig();
        } else {
          uiState.subCursor = (uint8_t)(((int)uiState.subCursor + dir + 4) % 4);
        }
        break;

      case SUB_WEATHER:
        uiState.subCursor = (uint8_t)(((int)uiState.subCursor + dir + 2) % 2);
        break;

      case SUB_SPEEDTEST:
        uiState.subCursor = (uint8_t)(((int)uiState.subCursor + dir + 2) % 2);
        break;

      case SUB_SETTINGS:
        uiState.subCursor = (uint8_t)(((int)uiState.subCursor + dir + 5) % 5);
        break;

      case SUB_GRAPH:
      case SUB_BREATH:
      case SUB_WEBINFO:
      default:
        break;
    }
    return;
  }

  // --- B) PAGINA POMODORO IN MODIFICA DURATA ---
  if (uiState.page == PAGE_POMODORO && uiState.pomoEditMode) {
    const int nextMin = appCfg.pomoMinutes + dir * 5;
    appCfg.pomoMinutes = (uint8_t)constrain(nextMin, 5, 60);
    uiState.pomoMinutes = appCfg.pomoMinutes;
    uiState.pomoSecondsLeft = appCfg.pomoMinutes * 60;
    return;
  }

  // --- C) MENU 2x2 SU 2 PAGINE (8 VOCI: 0..7) CON USCITA FLUIDA ---
  if (uiState.page == PAGE_MENU) {
    const int nextCursor = (int)uiState.menuCursor + dir;
    if (nextCursor > 7) {
      uiState.menuCursor = 0;
      uiState.page = PAGE_CLOCK;
    } else if (nextCursor < 0) {
      uiState.menuCursor = 0;
      uiState.page = PAGE_CLIMATE;
    } else {
      uiState.menuCursor = (uint8_t)nextCursor;
    }
    return;
  }

  // --- D) NAVIGAZIONE TRA LE 4 SCHERMATE PRINCIPALI ---
  uiState.pomoEditMode = false;
  const int nextPage = ((int)uiState.page + dir + (int)PAGE_COUNT) % (int)PAGE_COUNT;
  uiState.page = (Page)nextPage;
  if (uiState.page == PAGE_MENU) {
    uiState.menuCursor = (dir > 0) ? 0 : 7;
  }
}

void handleSingleClick(unsigned long now) {
  if (alarmRinging) {
    stopAlarm();
    return;
  }

  // --- A) DENTRO UNA PAGINA SECONDARIA ---
  if (uiState.subPage != SUB_NONE) {
    switch (uiState.subPage) {
      case SUB_LED:
        if (uiState.subCursor == 2) {
          exitSubPage(now);
        } else {
          uiState.subEditing = !uiState.subEditing;
          if (!uiState.subEditing) configMgr.save(appCfg);
          beepConfirm(now);
        }
        break;

      case SUB_ALARM:
        if (uiState.subCursor == 0) {
          appCfg.alarmEnabled = !appCfg.alarmEnabled;
          syncUiFromConfig();
          configMgr.save(appCfg);
          beepConfirm(now);
        } else if (uiState.subCursor == 1 || uiState.subCursor == 2) {
          uiState.subEditing = !uiState.subEditing;
          if (!uiState.subEditing) configMgr.save(appCfg);
          beepConfirm(now);
        } else {
          exitSubPage(now);
        }
        break;

      case SUB_WEATHER:
        if (uiState.subCursor == 0) {
          weatherSvc.requestRefresh();
          beepConfirm(now);
        } else {
          exitSubPage(now);
        }
        break;

      case SUB_BREATH:
        toggleBoxBreathingPause(now);
        beepClick(now);
        break;

      case SUB_SPEEDTEST:
        if (uiState.subCursor == 0) {
          speedtestSvc.start(uiState.wifiConnected);
          beepConfirm(now);
        } else {
          exitSubPage(now);
        }
        break;

      case SUB_GRAPH:
      case SUB_WEBINFO:
        exitSubPage(now);
        break;

      case SUB_SETTINGS:
        switch (uiState.subCursor) {
          case 0:
            appCfg.darkMode = !appCfg.darkMode;
            break;
          case 1:
            appCfg.buzzerEnabled = !appCfg.buzzerEnabled;
            break;
          case 2:
            appCfg.autoBrightness = !appCfg.autoBrightness;
            break;
          case 3:
            appCfg.tftRotation = (appCfg.tftRotation == 1) ? 3 : 1;
            tft.setRotation(appCfg.tftRotation);
            needsFullRedraw = true;
            break;
          case 4:
          default:
            exitSubPage(now);
            return;
        }
        syncUiFromConfig();
        configMgr.save(appCfg);
        updateBacklight();
        updateLeds(now);
        beepConfirm(now);
        break;

      default:
        exitSubPage(now);
        break;
    }
    return;
  }

  // --- B) SCHERMATE PRINCIPALI ---
  if (uiState.page == PAGE_POMODORO) {
    if (uiState.pomoEditMode) {
      uiState.pomoEditMode = false;
      configMgr.save(appCfg);
      beepConfirm(now);
    } else {
      uiState.pomoRunning = !uiState.pomoRunning;
      lastPomoTick = now;
      beepConfirm(now);
      updateLeds(now);
      if (uiState.pomoRunning) {
        fireWebhookIfEnabled(appCfg.whPomoStart, "pomo_start", appCfg.pomoMinutes);
      }
    }
  } else if (uiState.page == PAGE_MENU) {
    const SubPage target = (SubPage)(uiState.menuCursor + 1);
    if (target == SUB_BREATH) {
      startBoxBreathing(now);
    } else if (target == SUB_SPEEDTEST) {
      uiState.subPage = SUB_SPEEDTEST;
      uiState.subCursor = 0;
      uiState.subEditing = false;
      speedtestSvc.start(uiState.wifiConnected);
    } else {
      uiState.subPage = target;
      uiState.subCursor = 0;
      uiState.subEditing = false;
    }
    beepConfirm(now);
  } else {
    beepClick(now);
    uiState.page = PAGE_POMODORO;
  }
}

void handleDoubleClick(unsigned long now) {
  if (alarmRinging) {
    stopAlarm();
    return;
  }
  if (uiState.subPage == SUB_NONE && uiState.page == PAGE_POMODORO) {
    uiState.pomoRunning = false;
    uiState.pomoEditMode = !uiState.pomoEditMode;
    if (!uiState.pomoEditMode) {
      configMgr.save(appCfg);
    }
    beepConfirm(now);
    updateLeds(now);
  }
}

void handleLongPress(unsigned long now) {
  if (alarmRinging) {
    stopAlarm();
    return;
  }
  if (uiState.subPage != SUB_NONE) {
    if (uiState.subEditing) {
      configMgr.save(appCfg);
    }
    exitSubPage(now);
  } else {
    appCfg.darkMode = !appCfg.darkMode;
    syncUiFromConfig();
    configMgr.save(appCfg);
    beepConfirm(now);
    updateLeds(now);
  }
}

void handleTouchSensor(unsigned long now) {
  const bool touched = (digitalRead(TOUCH_PIN) == TOUCH_ACTIVE);

  if (touched && !touchPressed) {
    touchPressed = true;
    touchLongHandled = false;
    touchDismissedAlarm = false;
    touchDownTime = now;

    // Se la sveglia sta suonando, un semplice tocco sul tetto la spegne subito!
    if (alarmRinging) {
      stopAlarm();
      updateLeds(now);
      touchDismissedAlarm = true;
    }
  } else if (touched && touchPressed && !touchLongHandled && !touchDismissedAlarm) {
    // Tocco prolungato (0.7s) sul tetto -> Accende / Spegne al volo la luce LED inferiore
    if (now - touchDownTime >= 700UL) {
      touchLongHandled = true;
      if (appCfg.ledPreset == LED_PRESET_OFF) {
        appCfg.ledPreset = (lastNonOffLedPreset != LED_PRESET_OFF)
                               ? lastNonOffLedPreset
                               : LED_PRESET_WARM_BRAUN;
      } else {
        lastNonOffLedPreset = appCfg.ledPreset;
        appCfg.ledPreset = LED_PRESET_OFF;
      }
      syncUiFromConfig();
      configMgr.save(appCfg);
      updateLeds(now);
      beepConfirm(now);
    }
  } else if (!touched && touchPressed) {
    touchPressed = false;
    // Tocco breve (45..700 ms) sul tetto -> Cambia istantaneamente Tema Chiaro / Scuro
    if (!touchLongHandled && !touchDismissedAlarm && (now - touchDownTime >= 45UL)) {
      appCfg.darkMode = !appCfg.darkMode;
      syncUiFromConfig();
      configMgr.save(appCfg);
      updateLeds(now);
      beepConfirm(now);
    }
  }
}

void handleInputs(unsigned long now) {
  // 1. Sensore Touch capacitivo superiore TTP223 (GPIO 4)
  handleTouchSensor(now);

  // 2. Rotazione encoder (con debounce 3 ms per KY-040)
  const int clkState = digitalRead(ENC_CLK);
  if (clkState != lastEncClk && clkState == LOW) {
    if (now - lastEncMs >= 3UL) {
      lastEncMs = now;
      const int dir = (digitalRead(ENC_DT) != clkState) ? 1 : -1;
      handleRotate(dir, now);
    }
  }
  lastEncClk = clkState;

  // 3. Pulsante encoder (Click, Doppio Click, Long Press 0.8s)
  const bool swDown = (digitalRead(ENC_SW) == LOW);

  if (swDown && !btnPressed) {
    btnPressed = true;
    longPressHandled = false;
    btnDownTime = now;
  } else if (swDown && btnPressed && !longPressHandled) {
    if (now - btnDownTime >= 800UL) {
      longPressHandled = true;
      clickCount = 0;
      handleLongPress(now);
    }
  } else if (!swDown && btnPressed) {
    btnPressed = false;
    if (!longPressHandled && (now - btnDownTime >= 35UL)) {
      clickCount++;
      lastReleaseTime = now;
      if (clickCount == 2) {
        clickCount = 0;
        handleDoubleClick(now);
      }
    }
  }

  if (clickCount == 1 && !btnPressed && (now - lastReleaseTime > 300UL)) {
    clickCount = 0;
    handleSingleClick(now);
  }
}

// ==========================================
// 11. SETUP & LOOP
// ==========================================
void setup() {
  Serial.begin(115200);

  memset(&uiState, 0, sizeof(uiState));
  memset(&history24h, 0, sizeof(history24h));

  configMgr.load(appCfg);
  statsLogger.begin();
  webhookSvc.begin();

  syncUiFromConfig();
  uiState.page = PAGE_CLOCK;
  uiState.subPage = SUB_NONE;
  uiState.pomoSecondsLeft = appCfg.pomoMinutes * 60;
  uiState.hour = 16;
  uiState.minute = 24;

  pinMode(TFT_LED, OUTPUT);
  analogWrite(TFT_LED, 200);

  pinMode(ENC_CLK, INPUT_PULLUP);
  pinMode(ENC_DT, INPUT_PULLUP);
  pinMode(ENC_SW, INPUT_PULLUP);
  pinMode(TOUCH_PIN, INPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(LDR_PIN, INPUT);

  dht.begin();

  // Spegne eventuali LED oltre il 6° rimasti accesi e inizializza tutti i 14 LED
  flushAllPhysicalLedsOnBoot();
  strip.begin();
  strip.clear();
  strip.show();

  SPI.begin(TFT_SCK, TFT_MISO, TFT_MOSI, TFT_CS);
  tft.init(240, 320);
  tft.setSPISpeed(40000000);
  tft.invertDisplay(false);
  tft.setRotation(appCfg.tftRotation);

  if (!ui.begin()) {
    Serial.println("ERRORE: impossibile allocare framebuffer grafico!");
  }

  ui.drawSplash(tft, appCfg.darkMode, "Connessione Wi-Fi...");

  webPortal.begin(&appCfg, &configMgr, &statsLogger);

  WiFi.mode(WIFI_STA);
  WiFi.begin(appCfg.wifiSsid, appCfg.wifiPass);
  const unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && (millis() - t0) < 10000UL) {
    delay(100);
  }

  if (WiFi.status() == WL_CONNECTED) {
    uiState.wifiConnected = true;
    uiState.apMode = false;
    configTzTime(TZ_INFO, "pool.ntp.org", "time.nist.gov");
    webPortal.startStationMode();
    weatherSvc.begin();
  } else {
    uiState.wifiConnected = false;
    uiState.apMode = true;
    webPortal.startCaptivePortal();
    ui.drawSplash(tft, appCfg.darkMode, "AP: DeskClock-Setup");
    delay(1200);
  }
  updateIpString();

  const unsigned long now = millis();
  pollClockAndAlarm(now);

  const float initT = dht.readTemperature();
  const float initH = dht.readHumidity();
  if (!isnan(initT) && !isnan(initH)) {
    uiState.tempC = initT;
    uiState.humPct = initH;
    uiState.sensorValid = true;
    history24h.push(initT, initH);
    uiState.historyCount = history24h.count;
    firstHistoryPushed = true;
    statsLogger.onClimateSample(initT, initH, uiState.hasValidTime, time(nullptr), uiState.hour);
  }

  lastHistorySample = now;
  updateBacklight();
  updateLeds(now);
  beepConfirm(now);

  prevUiState = uiState;
  needsFullRedraw = true;
}

void loop() {
  const unsigned long now = millis();

  // 1. Input touch TTP223 + encoder KY-040 & audio non bloccante
  handleInputs(now);
  updateBuzzer(now);

  // 2. Animazione Box Breathing 4-4-4-4 (~25 FPS quando la vista è attiva)
  if (uiState.subPage == SUB_BREATH && uiState.breathRunning && (now - lastBreathAnim >= 40UL)) {
    lastBreathAnim = now;
    updateBoxBreathing(now);
    updateLeds(now);
  }

  // 3. WebServer + DNS Captive Portal (non bloccante)
  PortalLiveStatus live;
  live.wifiConnected   = uiState.wifiConnected;
  live.apMode          = uiState.apMode;
  strncpy(live.ipStr, uiState.ipStr, sizeof(live.ipStr));
  live.hasValidTime    = uiState.hasValidTime;
  live.fullYear        = currentFullYear;
  live.month1to12      = (uint8_t)(uiState.mon + 1);
  live.mday            = uiState.mday;
  live.hour            = uiState.hour;
  live.minute          = uiState.minute;
  live.tempC           = uiState.tempC;
  live.humPct          = uiState.humPct;
  live.sensorValid     = uiState.sensorValid;
  live.pomoSecondsLeft = uiState.pomoSecondsLeft;
  live.pomoRunning     = uiState.pomoRunning;
  live.alarmRinging    = alarmRinging;
  live.nightActive     = uiState.nightActive;
  live.windDownActive  = uiState.windDownActive;
  live.weather         = uiState.weather;
  live.speedtest       = uiState.speedtest;

  webPortal.update(now, live);

  const PortalChangeFlags webChanges = webPortal.consumeChanges();
  if (webChanges.settingsChanged) {
    syncUiFromConfig();
    if (webChanges.rotationChanged) {
      tft.setRotation(appCfg.tftRotation);
      needsFullRedraw = true;
    }
    pollClockAndAlarm(now);
    updateBacklight();
    updateLeds(now);
  }
  if (webChanges.weatherChanged) {
    weatherSvc.requestRefresh();
  }
  if (webChanges.pomoToggleRequested) {
    uiState.pomoRunning = !uiState.pomoRunning;
    lastPomoTick = now;
    updateLeds(now);
    if (uiState.pomoRunning) {
      fireWebhookIfEnabled(appCfg.whPomoStart, "pomo_start", appCfg.pomoMinutes);
    }
  }
  if (webChanges.pomoResetRequested) {
    uiState.pomoRunning = false;
    uiState.pomoSecondsLeft = appCfg.pomoMinutes * 60;
    updateLeds(now);
  }
  if (webChanges.alarmStopRequested) {
    stopAlarm();
    updateLeds(now);
  }
  if (webChanges.speedtestRequested) {
    speedtestSvc.start(uiState.wifiConnected);
  }
  if (webChanges.breathStartRequested) {
    startBoxBreathing(now);
  }

  // 4. Controllo Wi-Fi non bloccante ogni 15s (solo in STA mode)
  if (!uiState.apMode && (now - lastWifiCheck >= 15000UL)) {
    lastWifiCheck = now;
    const bool connected = (WiFi.status() == WL_CONNECTED);
    uiState.wifiConnected = connected;
    if (connected) {
      updateIpString();
    } else {
      WiFi.reconnect();
    }
  }

  // 5. Meteo Open-Meteo & Speedtest (task asincroni, zero blocchi sul loop)
  weatherSvc.update(now, uiState.wifiConnected, appCfg.weatherLat, appCfg.weatherLon);
  uiState.weather = weatherSvc.getData();
  uiState.speedtest = speedtestSvc.getData();

  // 6. Luminosità schermo & 14 LED
  if (now - lastLdrRead >= 400UL) {
    lastLdrRead = now;
    updateBacklight();
    if (appCfg.ledPreset != LED_PRESET_RAINBOW && !alarmRinging &&
        !(uiState.subPage == SUB_BREATH && uiState.breathRunning)) {
      updateLeds(now);
    }
  }
  if ((appCfg.ledPreset == LED_PRESET_RAINBOW || alarmRinging) &&
      !(uiState.subPage == SUB_BREATH && uiState.breathRunning) &&
      (now - lastLedAnim >= 60UL)) {
    lastLedAnim = now;
    updateLeds(now);
  }

  // 7. Sensore DHT22 ogni 3s + buffer 24h ogni 15m + logger LittleFS 7g (scrive 1 volta/ora)
  if (now - lastDhtRead >= 3000UL) {
    lastDhtRead = now;
    const float t = dht.readTemperature();
    const float h = dht.readHumidity();
    if (!isnan(t) && !isnan(h)) {
      uiState.tempC = t;
      uiState.humPct = h;
      uiState.sensorValid = true;
      statsLogger.onClimateSample(t, h, uiState.hasValidTime, time(nullptr), uiState.hour);
      if (!firstHistoryPushed) {
        history24h.push(t, h);
        uiState.historyCount = history24h.count;
        firstHistoryPushed = true;
        lastHistorySample = now;
      }
    }
  }
  if (uiState.sensorValid && (now - lastHistorySample >= 900000UL)) {
    lastHistorySample = now;
    history24h.push(uiState.tempC, uiState.humPct);
    uiState.historyCount = history24h.count;
  }

  // 8. Orologio, Sveglia, Notte e Wind-Down ogni 250 ms
  if (now - lastClockPoll >= 250UL) {
    lastClockPoll = now;
    pollClockAndAlarm(now);
  }

  // 9. Tick Pomodoro
  if (uiState.pomoRunning && (now - lastPomoTick >= 1000UL)) {
    lastPomoTick += 1000UL;
    if (now - lastPomoTick >= 3000UL) {
      lastPomoTick = now;
    }
    if (uiState.pomoSecondsLeft > 0) {
      uiState.pomoSecondsLeft--;
    } else {
      uiState.pomoRunning = false;
      beepPomoDone(now);
      statsLogger.recordPomodoro(uiState.hasValidTime, currentFullYear,
                                 (uint8_t)(uiState.mon + 1), uiState.mday, appCfg.pomoMinutes);
      fireWebhookIfEnabled(appCfg.whPomoEnd, "pomo_end", appCfg.pomoMinutes);
      uiState.pomoSecondsLeft = appCfg.pomoMinutes * 60;
      updateLeds(now);
    }
  }

  // 10. Rendering grafico (full o delta senza flicker)
  if (needsFullRedraw) {
    needsFullRedraw = false;
    ui.renderFull(tft, uiState, history24h);
    prevUiState = uiState;
  } else {
    ui.renderDelta(tft, prevUiState, uiState, history24h);
    prevUiState = uiState;
  }
}
