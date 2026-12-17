#include <WiFi.h>
#include <time.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <DHT.h>
#include <Adafruit_NeoPixel.h>

#include "config_manager.h"
#include "speedtest_service.h"
#include "weather_service.h"
#include "web_portal.h"
#include "ui_theme.h"
#include "ui_screens.h"

// ==========================================
// 1. CONFIGURAZIONE FUSO ORARIO & SENSORE LUCE
// ==========================================
// Fuso orario Italia (CET/CEST automatico)
static const char* const TZ_INFO = "CET-1CEST,M3.5.0,M10.5.0/3";

// Se coprendo l'LDR lo schermo si schiarisce invece di scurirsi, metti 'true'
#define LDR_INVERT false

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
#define DHT_PIN    5
#define DHT_TYPE   DHT22
#define LED_PIN    7   // WS2812B DIN (con resistenza 330 Ohm)
#define BUZZER_PIN 21  // Buzzer passivo

#define NUM_LEDS   6

// ==========================================
// 3. OGGETTI HARDWARE & SERVIZI
// ==========================================
Adafruit_ST7789 tft = Adafruit_ST7789(TFT_CS, TFT_DC, TFT_RST);
DHT dht(DHT_PIN, DHT_TYPE);
Adafruit_NeoPixel strip(NUM_LEDS, LED_PIN, NEO_GRB + NEO_KHZ800);

ConfigManager configMgr;
AppConfig appCfg;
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

// Temporizzazioni non bloccanti (tutte unsigned long per rollover sicuro)
unsigned long lastDhtRead = 0;
unsigned long lastLdrRead = 0;
unsigned long lastLedAnim = 0;
unsigned long lastClockPoll = 0;
unsigned long lastPomoTick = 0;
unsigned long lastWifiCheck = 0;
unsigned long lastHistorySample = 0;
bool firstHistoryPushed = false;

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

inline void beepClick(unsigned long now)   { startToneSeq(TONE_CLICK, 1, now, false); }
inline void beepConfirm(unsigned long now) { startToneSeq(TONE_CONFIRM, 2, now, false); }
inline void beepPomoDone(unsigned long now){ startToneSeq(TONE_POMO, 3, now, false); }

// ==========================================
// 6. SINCRONIZZAZIONE STATO UI <-> CONFIG
// ==========================================
void syncUiFromConfig() {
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

// ==========================================
// 7. BACKLIGHT & LED WS2812B (PRESET + ALBA + NOTTE)
// ==========================================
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

void updateLeds(unsigned long now) {
  // Effetto alba graduale durante la sveglia (60 secondi)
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

  // Modalità Notte o preset Spento -> LED spenti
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
  strip.setBrightness(bri);

  if (appCfg.ledPreset == LED_PRESET_RAINBOW) {
    rainbowHue += 384;
    for (int i = 0; i < NUM_LEDS; i++) {
      const uint16_t h = rainbowHue + (uint16_t)(i * (65536 / NUM_LEDS));
      strip.setPixelColor(i, strip.gamma32(strip.ColorHSV(h, 230, 255)));
    }
  } else {
    uint32_t col;
    if (uiState.pomoRunning && appCfg.ledPreset == LED_PRESET_WARM_BRAUN) {
      col = strip.Color(255, 95, 15);
    } else {
      switch (appCfg.ledPreset) {
        case LED_PRESET_WARM_BRAUN:   col = strip.Color(255, 175, 80); break;
        case LED_PRESET_FOCUS_ORANGE: col = strip.Color(255, 95, 15);  break;
        case LED_PRESET_RELAX_BLUE:   col = strip.Color(50, 140, 255); break;
        case LED_PRESET_CUSTOM_WEB:   col = strip.Color(appCfg.ledCustomR, appCfg.ledCustomG, appCfg.ledCustomB); break;
        default:                      col = strip.Color(255, 175, 80); break;
      }
    }
    for (int i = 0; i < NUM_LEDS; i++) strip.setPixelColor(i, col);
  }
  strip.show();
}

// ==========================================
// 8. ORA, SVEGLIA E MODALITÀ NOTTE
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
    uiState.hour   = (uint8_t)timeinfo.tm_hour;
    uiState.minute = (uint8_t)timeinfo.tm_min;
    uiState.second = (uint8_t)timeinfo.tm_sec;
    uiState.wday   = (uint8_t)timeinfo.tm_wday;
    uiState.mday   = (uint8_t)timeinfo.tm_mday;
    uiState.mon    = (uint8_t)timeinfo.tm_mon;

    uiState.nightActive = ConfigManager::isInNightWindow(appCfg, uiState.hour);

    // Controllo trigger sveglia (1 volta per minuto esatto)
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
    }
  } else {
    uiState.hasValidTime = false;
    uiState.second = (uint8_t)((now / 1000UL) % 60UL);
    uiState.nightActive = false;
  }

  // Ripete melodia ogni 2.4s finché non viene spenta (timeout sicurezza 5 min)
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
// 9. INPUT ENCODER (NAVIGAZIONE 4 PAGINE + MENU 3x2 + 6 SUB)
// ==========================================
void exitSubPage(unsigned long now) {
  uiState.subPage = SUB_NONE;
  uiState.subEditing = false;
  uiState.subCursor = 0;
  uiState.page = PAGE_MENU;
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

      case SUB_SETTINGS:
        uiState.subCursor = (uint8_t)(((int)uiState.subCursor + dir + 6) % 6);
        break;

      case SUB_SPEEDTEST:
        uiState.subCursor = (uint8_t)(((int)uiState.subCursor + dir + 2) % 2);
        break;

      case SUB_GRAPH:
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

  // --- C) MENU 3x2: SCORRE LE 6 ICONE E POI PASSA ALLA PAGINA PRINCIPALE ADIACENTE ---
  if (uiState.page == PAGE_MENU) {
    const int nextCursor = (int)uiState.menuCursor + dir;
    if (nextCursor > 5) {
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
    uiState.menuCursor = (dir > 0) ? 0 : 5;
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
            uiState.subPage = SUB_SPEEDTEST;
            uiState.subCursor = 0;
            uiState.subEditing = false;
            speedtestSvc.start(uiState.wifiConnected);
            beepConfirm(now);
            return;
          case 5:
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

      case SUB_SPEEDTEST:
        if (uiState.subCursor == 0) {
          speedtestSvc.start(uiState.wifiConnected);
          beepConfirm(now);
        } else {
          uiState.subPage = SUB_SETTINGS;
          uiState.subCursor = 4;
          beepClick(now);
        }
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
    }
  } else if (uiState.page == PAGE_MENU) {
    uiState.subPage = (SubPage)(uiState.menuCursor + 1);
    uiState.subCursor = 0;
    uiState.subEditing = false;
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
    // Su schermate principali: cambia tema Chiaro/Scuro
    appCfg.darkMode = !appCfg.darkMode;
    syncUiFromConfig();
    configMgr.save(appCfg);
    beepConfirm(now);
    updateLeds(now);
  }
}

void handleInputs(unsigned long now) {
  // 1. Rotazione encoder (con debounce 3 ms per KY-040)
  const int clkState = digitalRead(ENC_CLK);
  if (clkState != lastEncClk && clkState == LOW) {
    if (now - lastEncMs >= 3UL) {
      lastEncMs = now;
      const int dir = (digitalRead(ENC_DT) != clkState) ? 1 : -1;
      handleRotate(dir, now);
    }
  }
  lastEncClk = clkState;

  // 2. Pulsante encoder (Click, Doppio Click, Long Press 0.8s)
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
// 10. SETUP & LOOP
// ==========================================
void setup() {
  Serial.begin(115200);

  memset(&uiState, 0, sizeof(uiState));
  memset(&history24h, 0, sizeof(history24h));

  configMgr.load(appCfg);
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
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(LDR_PIN, INPUT);

  dht.begin();
  strip.begin();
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

  webPortal.begin(&appCfg, &configMgr);

  // Tentativo connessione Wi-Fi salvato (timeout 10s -> fallback Captive Portal)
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

  // Prima lettura DHT22
  const float initT = dht.readTemperature();
  const float initH = dht.readHumidity();
  if (!isnan(initT) && !isnan(initH)) {
    uiState.tempC = initT;
    uiState.humPct = initH;
    uiState.sensorValid = true;
    history24h.push(initT, initH);
    uiState.historyCount = history24h.count;
    firstHistoryPushed = true;
  }

  const unsigned long now = millis();
  lastHistorySample = now;
  pollClockAndAlarm(now);
  updateBacklight();
  updateLeds(now);
  beepConfirm(now);

  prevUiState = uiState;
  needsFullRedraw = true;
}

void loop() {
  const unsigned long now = millis();

  // 1. Input encoder & audio non bloccante
  handleInputs(now);
  updateBuzzer(now);

  // 2. WebServer + DNS Captive Portal (non bloccante)
  PortalLiveStatus live;
  live.wifiConnected   = uiState.wifiConnected;
  live.apMode          = uiState.apMode;
  strncpy(live.ipStr, uiState.ipStr, sizeof(live.ipStr));
  live.hasValidTime    = uiState.hasValidTime;
  live.hour            = uiState.hour;
  live.minute          = uiState.minute;
  live.tempC           = uiState.tempC;
  live.humPct          = uiState.humPct;
  live.sensorValid     = uiState.sensorValid;
  live.pomoSecondsLeft = uiState.pomoSecondsLeft;
  live.pomoRunning     = uiState.pomoRunning;
  live.alarmRinging    = alarmRinging;
  live.nightActive     = uiState.nightActive;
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
  }
  if (webChanges.pomoResetRequested) {
    uiState.pomoRunning = false;
    uiState.pomoSecondsLeft = appCfg.pomoMinutes * 60;
    updateLeds(now);
  }
  if (webChanges.alarmStopRequested) {
    stopAlarm();
  }
  if (webChanges.speedtestRequested) {
    speedtestSvc.start(uiState.wifiConnected);
  }

  // 3. Controllo Wi-Fi non bloccante ogni 15s (solo in STA mode)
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

  // 4. Meteo Open-Meteo & Speedtest (task FreeRTOS Core 0, zero blocchi sul loop)
  weatherSvc.update(now, uiState.wifiConnected, appCfg.weatherLat, appCfg.weatherLon);
  uiState.weather = weatherSvc.getData();
  uiState.speedtest = speedtestSvc.getData();

  // 5. Luminosità schermo & LED
  if (now - lastLdrRead >= 400UL) {
    lastLdrRead = now;
    updateBacklight();
    if (appCfg.ledPreset != LED_PRESET_RAINBOW && !alarmRinging) {
      updateLeds(now);
    }
  }
  if ((appCfg.ledPreset == LED_PRESET_RAINBOW || alarmRinging) && (now - lastLedAnim >= 60UL)) {
    lastLedAnim = now;
    updateLeds(now);
  }

  // 6. Sensore DHT22 ogni 3s + buffer circolare 24h ogni 15 min
  if (now - lastDhtRead >= 3000UL) {
    lastDhtRead = now;
    const float t = dht.readTemperature();
    const float h = dht.readHumidity();
    if (!isnan(t) && !isnan(h)) {
      uiState.tempC = t;
      uiState.humPct = h;
      uiState.sensorValid = true;
      if (!firstHistoryPushed) {
        history24h.push(t, h);
        uiState.historyCount = history24h.count;
        firstHistoryPushed = true;
        lastHistorySample = now;
      }
    }
  }
  if (uiState.sensorValid && (now - lastHistorySample >= 900000UL)) { // 15 min
    lastHistorySample = now;
    history24h.push(uiState.tempC, uiState.humPct);
    uiState.historyCount = history24h.count;
  }

  // 7. Orologio, Sveglia e Modalità Notte ogni 250 ms
  if (now - lastClockPoll >= 250UL) {
    lastClockPoll = now;
    pollClockAndAlarm(now);
  }

  // 8. Tick Pomodoro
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
      uiState.pomoSecondsLeft = appCfg.pomoMinutes * 60;
      updateLeds(now);
    }
  }

  // 9. Rendering grafico (full o delta senza flicker)
  if (needsFullRedraw) {
    needsFullRedraw = false;
    ui.renderFull(tft, uiState, history24h);
    prevUiState = uiState;
  } else {
    ui.renderDelta(tft, prevUiState, uiState, history24h);
    prevUiState = uiState;
  }
}
