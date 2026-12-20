#include <WiFi.h>
#include <time.h>
#include <math.h>
#include <SPI.h>
#include <esp_arduino_version.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <DHT.h>
#include <Adafruit_NeoPixel.h>

#include "buzzer_audio.h"
#include "config_manager.h"
#include "led_effects.h"
#include "speedtest_service.h"
#include "stats_logger.h"
#include "weather_service.h"
#include "webhook_service.h"
#include "web_portal.h"
#include "ui_theme.h"
#include "ui_screens.h"

// ==========================================
// 1. CONFIGURAZIONE FUSO ORARIO & SENSORI
// ==========================================
static const char* const TZ_INFO = "CET-1CEST,M3.5.0,M10.5.0/3";

// Se coprendo l'LDR lo schermo si schiarisce invece di scurirsi, metti 'true'
#define LDR_INVERT   false
// Il modulo TTP223 standard ha uscita attiva HIGH al tocco (metti false se invertito)
#define TOUCH_ACTIVE HIGH

// ==========================================
// 2. PINOUT DEFINITIVO ESP32-S3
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
#define BUZZER_PIN 2   // Buzzer passivo (aggiornato da GPIO 21 a GPIO 2)

// Striscia perimetrale ad anello da 13 LED WS2812B totali
#define NUM_LEDS   13

// Canale LEDC fallback per core 2.x (retroilluminazione separata dal buzzer)
static constexpr uint8_t TFT_BL_LEDC_CH_2X = 0;

// ==========================================
// 3. OGGETTI HARDWARE & SERVIZI
// ==========================================
Adafruit_ST7789 tft = Adafruit_ST7789(TFT_CS, TFT_DC, TFT_RST);
DHT dht(DHT_PIN, DHT_TYPE);
Adafruit_NeoPixel strip(NUM_LEDS, LED_PIN, NEO_GRB + NEO_KHZ800);

BuzzerAudio buzzer;
LedEffects ledFx;
ConfigManager configMgr;
AppConfig appCfg;
StatsLogger statsLogger;
WebhookService webhookSvc;
WeatherService weatherSvc;
SpeedtestService speedtestSvc;
WebPortal webPortal;
UiRenderer ui;

// ==========================================
// 4. STATO APPLICAZIONE
// ==========================================
UiState uiState;
UiState prevUiState;
bool needsFullRedraw = true;

// Temporizzazioni non bloccanti (unsigned long per rollover sicuro a 49.7 giorni)
unsigned long lastDhtRead    = 0;
unsigned long lastLdrRead    = 0;
unsigned long lastLedAnim    = 0;
unsigned long lastClockPoll  = 0;
unsigned long lastPomoTick   = 0;
unsigned long lastTimerTick  = 0;
unsigned long lastWifiCheck  = 0;
unsigned long lastBreathAnim = 0;

uint16_t currentFullYear = 2026;
float windDownProgress = 0.0f;
uint8_t lastNonOffLedPreset = LED_PRESET_WARM_BRAUN;

// Auto-Sleep schermo & risveglio Touch (GPIO 4)
bool isSleeping = false;
unsigned long lastActivityMs = 0;

// Stato animazione Box Breathing (4-4-4-4 = 4000 ms per fase)
unsigned long breathPhaseStartMs = 0;
unsigned long breathPausedElapsedMs = 0;

// Stato Cronometro (background, rollover-safe)
unsigned long swStartMs = 0;
uint32_t swAccumMs = 0;

int smoothLdr = 2000;

// Sveglia e Timer attivi
bool alarmRinging = false;
unsigned long alarmStartMs = 0;
int lastAlarmTriggerMinuteOfDay = -1;

bool timerRinging = false;
unsigned long timerAlertStartMs = 0;

// Encoder & Gestione Click / Doppio Click / Pressione Lunga
int lastEncClk = HIGH;
unsigned long lastEncMs = 0;
bool btnPressed = false;
bool longPressHandled = false;
bool btnConsumedForWake = false;
unsigned long btnDownTime = 0;
int clickCount = 0;
unsigned long lastReleaseTime = 0;

// Sensore Touch TTP223 su GPIO 4 (Wake-up se sleeping, Stop se allarme/timer, breve = Tema, lungo = LED)
bool touchPressed = false;
bool touchLongHandled = false;
bool touchDismissedAlert = false;
bool touchConsumedForWake = false;
unsigned long touchDownTime = 0;

// ==========================================
// 5. HELPER AUDIO, BACKLIGHT & SLEEP
// ==========================================
inline void beepClick(unsigned long now) {
  buzzer.playClick(now, appCfg.buzzerEnabled, uiState.nightActive);
}

inline void beepConfirm(unsigned long now) {
  buzzer.playConfirm(now, appCfg.buzzerEnabled, uiState.nightActive);
}

inline void beepPomoDone(unsigned long now) {
  buzzer.playPomoDone(now, appCfg.buzzerEnabled, uiState.nightActive);
}

void setBacklightDuty(uint8_t duty) {
#if defined(ESP_ARDUINO_VERSION) && (ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0))
  ledcWrite(TFT_LED, duty);
#else
  ledcWrite(TFT_BL_LEDC_CH_2X, duty);
#endif
}

void updateBacklight() {
  int raw = analogRead(LDR_PIN);
  if (LDR_INVERT) raw = 4095 - raw;
  smoothLdr = (smoothLdr * 7 + raw * 3) / 10;

  if (isSleeping) {
    setBacklightDuty(0);
    return;
  }

  int tftBri;
  if (appCfg.autoBrightness) {
    const int clampedLdr = constrain(smoothLdr, 300, 3600);
    tftBri = map(clampedLdr, 300, 3600, 45, 255);
  } else {
    tftBri = appCfg.manualBrightness;
  }
  if (uiState.nightActive && !alarmRinging && !timerRinging && tftBri > 55) {
    tftBri = 55;
  }
  setBacklightDuty((uint8_t)constrain(tftBri, 0, 255));
}

void updateLeds(unsigned long now) {
  LedRenderContext ctx;
  ctx.alarmRinging     = alarmRinging;
  ctx.alarmStartMs     = alarmStartMs;
  ctx.timerRinging     = timerRinging;
  ctx.isSleeping       = isSleeping;
  ctx.nightActive      = uiState.nightActive;
  ctx.breathActive     = (uiState.subPage == SUB_BREATH && uiState.breathRunning);
  ctx.breathStep       = uiState.breathStep;
  ctx.pomoRunning      = uiState.pomoRunning;
  ctx.windDownProgress = windDownProgress;
  ctx.smoothLdr        = smoothLdr;

  ledFx.update(strip, appCfg, ctx, now);
}

void wakeScreen(unsigned long now) {
  lastActivityMs = now;
  if (!isSleeping) return;
  isSleeping = false;
  updateBacklight();
  updateLeds(now);
  needsFullRedraw = true;
}

void enterSleep(unsigned long now) {
  if (isSleeping) return;
  isSleeping = true;
  setBacklightDuty(0);
  updateLeds(now);
}

// ==========================================
// 6. SINCRONIZZAZIONE STATO UI <-> CONFIG
// ==========================================
void syncUiFromConfig() {
  if (appCfg.ledPreset != LED_PRESET_OFF && appCfg.ledPreset < LED_PRESET_COUNT) {
    lastNonOffLedPreset = appCfg.ledPreset;
  }
  uiState.darkMode       = appCfg.darkMode;
  uiState.buzzerEnabled  = appCfg.buzzerEnabled;
  uiState.buzzerTone     = appCfg.buzzerTone;
  uiState.screenTimeout  = appCfg.screenTimeout;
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

void flushAllPhysicalLedsOnBoot() {
  // Spegne eventuali LED residui sulla striscia all'avvio prima di inizializzare i 13 LED
  Adafruit_NeoPixel cleaner(24, LED_PIN, NEO_GRB + NEO_KHZ800);
  cleaner.begin();
  cleaner.clear();
  cleaner.show();
  delay(5);
}

// ==========================================
// 7. BOX BREATHING (4-4-4-4)
// ==========================================
void startBoxBreathing(unsigned long now) {
  wakeScreen(now);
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
// 8. ORA, SVEGLIA, TIMER ALERT, NOTTE E WIND-DOWN
// ==========================================
void stopAlarm(unsigned long now) {
  if (!alarmRinging) return;
  alarmRinging = false;
  uiState.alarmRinging = false;
  if (!timerRinging) {
    buzzer.stop();
  }
  needsFullRedraw = true;
  updateBacklight();
  updateLeds(now);
}

void triggerTimerAlert(unsigned long now) {
  timerRinging = true;
  uiState.timerRinging = true;
  timerAlertStartMs = now;
  wakeScreen(now);
  buzzer.startAlert(appCfg.buzzerTone, now);
  updateLeds(now);
  needsFullRedraw = true;
}

void stopTimerAlert(unsigned long now) {
  if (!timerRinging) return;
  timerRinging = false;
  uiState.timerRinging = false;
  if (!alarmRinging) {
    buzzer.stop();
  }
  needsFullRedraw = true;
  updateBacklight();
  updateLeds(now);
}

bool stopAnyActiveAlert(unsigned long now) {
  if (!alarmRinging && !timerRinging) return false;
  alarmRinging = false;
  uiState.alarmRinging = false;
  timerRinging = false;
  uiState.timerRinging = false;
  buzzer.stop();
  wakeScreen(now);
  needsFullRedraw = true;
  updateBacklight();
  updateLeds(now);
  return true;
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
      wakeScreen(now);
      buzzer.startAlert(appCfg.buzzerTone, now);
      updateLeds(now);
      needsFullRedraw = true;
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

  // Timeout sicurezza 5 minuti per sveglia e timer
  if (alarmRinging && (now - alarmStartMs >= 300000UL)) {
    stopAlarm(now);
  }
  if (timerRinging && (now - timerAlertStartMs >= 300000UL)) {
    stopTimerAlert(now);
  }
}

// ==========================================
// 9. INPUT ENCODER + SENSORE TOUCH TTP223 (GPIO 4)
// ==========================================
void exitSubPage(unsigned long now) {
  if (!alarmRinging && !timerRinging) {
    buzzer.stop();
  }
  uiState.breathRunning = false;
  uiState.subPage = SUB_NONE;
  uiState.subEditing = false;
  uiState.subCursor = 0;
  uiState.page = PAGE_MENU;
  updateLeds(now);
  beepClick(now);
}

void handleRotate(int dir, unsigned long now) {
  if (stopAnyActiveAlert(now)) {
    return;
  }
  if (isSleeping) {
    // Risveglia lo schermo consumando questa rotazione senza spostare i menu
    wakeScreen(now);
    return;
  }
  lastActivityMs = now;

  // In modifica tono sveglia l'anteprima audio sostituisce il click
  const bool editingTone = (uiState.subPage == SUB_SETTINGS &&
                            uiState.subCursor == 2 && uiState.subEditing);
  if (!editingTone) {
    beepClick(now);
  }

  // --- A) DENTRO UNA PAGINA SECONDARIA ---
  if (uiState.subPage != SUB_NONE) {
    switch (uiState.subPage) {
      case SUB_LED:
        if (uiState.subEditing) {
          if (uiState.subCursor == 0) {
            appCfg.ledPreset = (uint8_t)(((int)appCfg.ledPreset + dir + LED_PRESET_COUNT) % LED_PRESET_COUNT);
          } else if (uiState.subCursor == 1) {
            const int nb = (int)appCfg.ledBrightness + dir * 10;
            appCfg.ledBrightness = (uint8_t)constrain(nb, 10, LED_MAX_SAFE_BRIGHTNESS);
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

      case SUB_TIMER:
        if (uiState.subEditing) {
          uiState.timerRunning = false;
          if (uiState.subCursor == 2) {
            uiState.timerSetMin = (uint8_t)(((int)uiState.timerSetMin + dir + 100) % 100);
          } else if (uiState.subCursor == 3) {
            uiState.timerSetSec = (uint8_t)(((int)uiState.timerSetSec + dir + 60) % 60);
          }
          uiState.timerTotalSec = (uint32_t)uiState.timerSetMin * 60UL + (uint32_t)uiState.timerSetSec;
          uiState.timerSecLeft  = uiState.timerTotalSec;
        } else {
          uiState.subCursor = (uint8_t)(((int)uiState.subCursor + dir + 5) % 5);
        }
        break;

      case SUB_STOPWATCH:
        uiState.subCursor = (uint8_t)(((int)uiState.subCursor + dir + 4) % 4);
        break;

      case SUB_WEATHER:
        uiState.subCursor = (uint8_t)(((int)uiState.subCursor + dir + 2) % 2);
        break;

      case SUB_SPEEDTEST:
        uiState.subCursor = (uint8_t)(((int)uiState.subCursor + dir + 2) % 2);
        break;

      case SUB_SETTINGS:
        if (uiState.subEditing) {
          if (uiState.subCursor == 2) {
            appCfg.buzzerTone = (uint8_t)(((int)appCfg.buzzerTone + dir + BUZZ_TONE_COUNT) % BUZZ_TONE_COUNT);
            syncUiFromConfig();
            // Riproduce breve anteprima del tono selezionato
            buzzer.playPreview(appCfg.buzzerTone, now);
          } else if (uiState.subCursor == 3) {
            appCfg.screenTimeout = (uint8_t)(((int)appCfg.screenTimeout + dir + SCR_TO_COUNT) % SCR_TO_COUNT);
            syncUiFromConfig();
          }
        } else {
          uiState.subCursor = (uint8_t)(((int)uiState.subCursor + dir + 7) % 7);
        }
        break;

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

  // --- C) MENU 2x2 SU 3 PAGINE (9 VOCI: 0..8) CON USCITA FLUIDA ---
  if (uiState.page == PAGE_MENU) {
    const int nextCursor = (int)uiState.menuCursor + dir;
    if (nextCursor >= (int)MENU_ITEM_COUNT) {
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
    uiState.menuCursor = (dir > 0) ? 0 : (uint8_t)(MENU_ITEM_COUNT - 1);
  }
}

void handleSingleClick(unsigned long now) {
  if (stopAnyActiveAlert(now)) {
    return;
  }
  lastActivityMs = now;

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

      case SUB_TIMER:
        if (uiState.subCursor == 0) {
          // Avvia / Pausa
          uiState.subEditing = false;
          if (uiState.timerRunning) {
            uiState.timerRunning = false;
          } else {
            if (uiState.timerSecLeft == 0UL) {
              uint32_t reload = (uint32_t)uiState.timerSetMin * 60UL + (uint32_t)uiState.timerSetSec;
              if (reload == 0UL) {
                uiState.timerSetMin = 1;
                uiState.timerSetSec = 0;
                reload = 60UL;
              }
              uiState.timerTotalSec = reload;
              uiState.timerSecLeft  = reload;
            }
            uiState.timerRunning = true;
            lastTimerTick = now;
          }
          beepConfirm(now);
        } else if (uiState.subCursor == 1) {
          // Reset
          uiState.subEditing = false;
          uiState.timerRunning = false;
          uiState.timerTotalSec = (uint32_t)uiState.timerSetMin * 60UL + (uint32_t)uiState.timerSetSec;
          uiState.timerSecLeft  = uiState.timerTotalSec;
          beepClick(now);
        } else if (uiState.subCursor == 2 || uiState.subCursor == 3) {
          // Modifica Minuti / Secondi
          uiState.subEditing = !uiState.subEditing;
          if (uiState.subEditing) {
            uiState.timerRunning = false;
          }
          beepConfirm(now);
        } else {
          exitSubPage(now);
        }
        break;

      case SUB_STOPWATCH:
        if (uiState.subCursor == 0) {
          // Start / Stop
          if (uiState.swRunning) {
            swAccumMs += (uint32_t)(now - swStartMs);
            uiState.swElapsedMs = swAccumMs;
            uiState.swRunning = false;
          } else {
            swStartMs = now;
            uiState.swRunning = true;
          }
          beepConfirm(now);
        } else if (uiState.subCursor == 1) {
          // Registra Giro / Lap
          if (uiState.swRunning || uiState.swElapsedMs > 0UL) {
            if (uiState.swRunning) {
              uiState.swElapsedMs = swAccumMs + (uint32_t)(now - swStartMs);
            }
            uiState.swLapMs = uiState.swElapsedMs;
            if (uiState.swLapCount < 99) uiState.swLapCount++;
            beepClick(now);
          }
        } else if (uiState.subCursor == 2) {
          // Reset Cronometro
          uiState.swRunning = false;
          swAccumMs = 0;
          uiState.swElapsedMs = 0;
          uiState.swLapMs = 0;
          uiState.swLapCount = 0;
          beepClick(now);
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
          if (!speedtestSvc.isRunning()) {
            speedtestSvc.start(uiState.wifiConnected);
          }
          beepConfirm(now);
        } else {
          exitSubPage(now);
        }
        break;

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
            // Suono Sveglia: entra/esce da modifica con anteprima audio
            uiState.subEditing = !uiState.subEditing;
            if (uiState.subEditing) {
              buzzer.playPreview(appCfg.buzzerTone, now);
            } else {
              buzzer.stop();
              configMgr.save(appCfg);
              beepConfirm(now);
            }
            syncUiFromConfig();
            return;
          case 3:
            // Auto-Sleep timeout: entra/esce da modifica
            uiState.subEditing = !uiState.subEditing;
            if (!uiState.subEditing) {
              configMgr.save(appCfg);
            }
            syncUiFromConfig();
            beepConfirm(now);
            return;
          case 4:
            appCfg.autoBrightness = !appCfg.autoBrightness;
            break;
          case 5:
            appCfg.tftRotation = (appCfg.tftRotation == 1) ? 3 : 1;
            tft.setRotation(appCfg.tftRotation);
            needsFullRedraw = true;
            break;
          case 6:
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
      if (!speedtestSvc.isRunning()) {
        speedtestSvc.start(uiState.wifiConnected);
      }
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
  if (stopAnyActiveAlert(now)) {
    return;
  }
  lastActivityMs = now;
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
  if (stopAnyActiveAlert(now)) {
    return;
  }
  lastActivityMs = now;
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
    touchDismissedAlert = false;
    touchConsumedForWake = false;
    touchDownTime = now;

    // 1. Se sveglia o timer stanno suonando, un tocco li spegne subito e sveglia lo schermo
    if (stopAnyActiveAlert(now)) {
      touchDismissedAlert = true;
      return;
    }

    // 2. Se lo schermo è in Auto-Sleep, il tocco viene CONSUMATO solo per il wake-up!
    if (isSleeping) {
      wakeScreen(now);
      touchConsumedForWake = true;
      return;
    }

    lastActivityMs = now;
  } else if (touched && touchPressed && !touchLongHandled && !touchDismissedAlert && !touchConsumedForWake) {
    // Tocco prolungato (0.7s) sul tetto -> Accende / Spegne al volo la luce LED inferiore
    if (now - touchDownTime >= 700UL) {
      touchLongHandled = true;
      lastActivityMs = now;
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
    // Tocco breve (45..700 ms) sul tetto -> Cambia Tema Chiaro / Scuro (solo se NON consumato per wake-up)
    if (!touchLongHandled && !touchDismissedAlert && !touchConsumedForWake && (now - touchDownTime >= 45UL)) {
      lastActivityMs = now;
      appCfg.darkMode = !appCfg.darkMode;
      syncUiFromConfig();
      configMgr.save(appCfg);
      updateLeds(now);
      beepConfirm(now);
    }
    touchConsumedForWake = false;
    touchDismissedAlert = false;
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
    btnConsumedForWake = false;
    btnDownTime = now;

    if (isSleeping && !alarmRinging && !timerRinging) {
      wakeScreen(now);
      btnConsumedForWake = true;
      clickCount = 0;
    } else {
      lastActivityMs = now;
    }
  } else if (swDown && btnPressed && !longPressHandled && !btnConsumedForWake) {
    if (now - btnDownTime >= 800UL) {
      longPressHandled = true;
      clickCount = 0;
      handleLongPress(now);
    }
  } else if (!swDown && btnPressed) {
    btnPressed = false;
    if (!longPressHandled && !btnConsumedForWake && (now - btnDownTime >= 35UL)) {
      clickCount++;
      lastReleaseTime = now;
      if (clickCount == 2) {
        clickCount = 0;
        handleDoubleClick(now);
      }
    }
    btnConsumedForWake = false;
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

  configMgr.load(appCfg);
  statsLogger.begin();
  webhookSvc.begin();

  syncUiFromConfig();
  uiState.page = PAGE_CLOCK;
  uiState.subPage = SUB_NONE;
  uiState.pomoSecondsLeft = appCfg.pomoMinutes * 60;
  uiState.timerSetMin   = 5;
  uiState.timerSetSec   = 0;
  uiState.timerTotalSec = 300;
  uiState.timerSecLeft  = 300;
  uiState.hour = 16;
  uiState.minute = 24;

  // Retroilluminazione PWM 5 kHz 8-bit su GPIO 14 (timer LEDC separato dal buzzer!)
  pinMode(TFT_LED, OUTPUT);
#if defined(ESP_ARDUINO_VERSION) && (ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0))
  ledcAttach(TFT_LED, 5000, 8);
#else
  ledcSetup(TFT_BL_LEDC_CH_2X, 5000, 8);
  ledcAttachPin(TFT_LED, TFT_BL_LEDC_CH_2X);
#endif
  setBacklightDuty(200);

  pinMode(ENC_CLK, INPUT_PULLUP);
  pinMode(ENC_DT, INPUT_PULLUP);
  pinMode(ENC_SW, INPUT_PULLUP);
  pinMode(TOUCH_PIN, INPUT);
  pinMode(LDR_PIN, INPUT);

  // Buzzer passivo non bloccante su GPIO 2 (LEDC 10-bit)
  buzzer.begin(BUZZER_PIN);

  dht.begin();

  // Spegne eventuali LED residui e inizializza i 13 LED WS2812B su GPIO 7
  flushAllPhysicalLedsOnBoot();
  ledFx.begin(strip);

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
  lastActivityMs = now;
  pollClockAndAlarm(now);

  const float initT = dht.readTemperature();
  const float initH = dht.readHumidity();
  if (!isnan(initT) && !isnan(initH)) {
    uiState.tempC = initT;
    uiState.humPct = initH;
    uiState.sensorValid = true;
    statsLogger.onClimateSample(initT, initH, uiState.hasValidTime, time(nullptr), uiState.hour);
  }

  updateBacklight();
  updateLeds(now);
  beepConfirm(now);

  prevUiState = uiState;
  needsFullRedraw = true;
}

void loop() {
  const unsigned long now = millis();

  // 1. Input touch TTP223 + encoder KY-040 & audio buzzer non bloccante
  handleInputs(now);
  buzzer.update(now);

  // 2. Controllo Auto-Sleep schermo (non dorme mai mentre sveglia o timer suonano)
  const unsigned long scrTimeoutMs = ConfigManager::screenTimeoutMs(appCfg.screenTimeout);
  if (!isSleeping && scrTimeoutMs > 0UL && !alarmRinging && !timerRinging &&
      (now - lastActivityMs >= scrTimeoutMs)) {
    enterSleep(now);
  }

  // 3. Animazione Box Breathing 4-4-4-4 (~25 FPS quando la vista è attiva)
  if (uiState.subPage == SUB_BREATH && uiState.breathRunning && (now - lastBreathAnim >= 40UL)) {
    lastBreathAnim = now;
    updateBoxBreathing(now);
    updateLeds(now);
  }

  // 4. WebServer + DNS Captive Portal (non bloccante)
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
  live.alarmRinging    = alarmRinging || timerRinging;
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
    wakeScreen(now);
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
    stopAnyActiveAlert(now);
  }
  if (webChanges.speedtestRequested) {
    if (!speedtestSvc.isRunning()) {
      speedtestSvc.start(uiState.wifiConnected);
    }
  }
  if (webChanges.breathStartRequested) {
    startBoxBreathing(now);
  }

  // 5. Controllo Wi-Fi non bloccante ogni 15s (solo in STA mode)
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

  // 6. Meteo Open-Meteo & Speedtest (task asincroni, zero blocchi sul loop)
  weatherSvc.update(now, uiState.wifiConnected, appCfg.weatherLat, appCfg.weatherLon);
  uiState.weather = weatherSvc.getData();
  uiState.speedtest = speedtestSvc.getData();

  // 7. Luminosità schermo & 13 LED WS2812B (animazioni fluide ~45 FPS non bloccanti)
  const bool ledAnimated = ConfigManager::isAnimatedLedPreset(appCfg.ledPreset) ||
                           alarmRinging || timerRinging;
  const bool breathDrivingLeds = (uiState.subPage == SUB_BREATH && uiState.breathRunning);

  if (now - lastLdrRead >= 400UL) {
    lastLdrRead = now;
    updateBacklight();
    if (!ledAnimated && !breathDrivingLeds) {
      updateLeds(now);
    }
  }
  if (!isSleeping && ledAnimated && !breathDrivingLeds && (now - lastLedAnim >= 22UL)) {
    lastLedAnim = now;
    updateLeds(now);
  }

  // 8. Sensore DHT22 ogni 3s + logger LittleFS 7g (scrive 1 volta/ora)
  if (now - lastDhtRead >= 3000UL) {
    lastDhtRead = now;
    const float t = dht.readTemperature();
    const float h = dht.readHumidity();
    if (!isnan(t) && !isnan(h)) {
      uiState.tempC = t;
      uiState.humPct = h;
      uiState.sensorValid = true;
      statsLogger.onClimateSample(t, h, uiState.hasValidTime, time(nullptr), uiState.hour);
    }
  }

  // 9. Orologio, Sveglia, Notte e Wind-Down ogni 250 ms
  if (now - lastClockPoll >= 250UL) {
    lastClockPoll = now;
    pollClockAndAlarm(now);
  }

  // 10. Tick Pomodoro (background)
  if (uiState.pomoRunning && (now - lastPomoTick >= 1000UL)) {
    lastPomoTick += 1000UL;
    if (now - lastPomoTick >= 3000UL) {
      lastPomoTick = now;
    }
    if (uiState.pomoSecondsLeft > 0) {
      uiState.pomoSecondsLeft--;
    } else {
      uiState.pomoRunning = false;
      wakeScreen(now);
      beepPomoDone(now);
      statsLogger.recordPomodoro(uiState.hasValidTime, currentFullYear,
                                 (uint8_t)(uiState.mon + 1), uiState.mday, appCfg.pomoMinutes);
      fireWebhookIfEnabled(appCfg.whPomoEnd, "pomo_end", appCfg.pomoMinutes);
      uiState.pomoSecondsLeft = appCfg.pomoMinutes * 60;
      updateLeds(now);
    }
  }

  // 11. Tick Timer conto alla rovescia (background, anche fuori dalla schermata Timer)
  if (uiState.timerRunning && (now - lastTimerTick >= 1000UL)) {
    lastTimerTick += 1000UL;
    if (now - lastTimerTick >= 3000UL) {
      lastTimerTick = now;
    }
    if (uiState.timerSecLeft > 1UL) {
      uiState.timerSecLeft--;
    } else {
      uiState.timerSecLeft = 0UL;
      uiState.timerRunning = false;
      triggerTimerAlert(now);
    }
  }

  // 12. Aggiornamento Cronometro (background, rollover-safe)
  if (uiState.swRunning) {
    uiState.swElapsedMs = swAccumMs + (uint32_t)(now - swStartMs);
  }

  // 13. Rendering grafico (saltato durante Auto-Sleep; full o delta al risveglio)
  if (!isSleeping) {
    if (needsFullRedraw) {
      needsFullRedraw = false;
      ui.renderFull(tft, uiState);
      prevUiState = uiState;
    } else {
      ui.renderDelta(tft, prevUiState, uiState);
      prevUiState = uiState;
    }
  }
}
