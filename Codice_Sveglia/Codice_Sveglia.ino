#include <WiFi.h>
#include <time.h>
#include <math.h>
#include <SPI.h>
#include <esp_arduino_version.h>
#include <esp_system.h>
#include "soc/gpio_reg.h"
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <DHT.h>
#include <Adafruit_NeoPixel.h>

#include "buzzer_audio.h"
#include "calendar_service.h"
#include "config_manager.h"
#include "led_effects.h"
#include "ota_service.h"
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

#define LDR_INVERT   false
#define TOUCH_ACTIVE HIGH

// ==========================================
// 2. PINOUT DEFINITIVO ESP32-S3 N16R8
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
#define LED_PIN    7   // 13 LED WS2812B DIN
#define BUZZER_PIN 2   // Buzzer passivo (PWM/LEDC + micro-impulso aptico)

#define NUM_LEDS   13

static constexpr uint8_t TFT_BL_LEDC_CH_2X = 0;
static constexpr unsigned long TOUCH_ANIM_DUR_MS = 220UL;
static constexpr unsigned long FLIP_ANIM_DUR_MS  = 190UL;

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
CalendarService calendarSvc;
OtaService otaSvc;
WebPortal webPortal;
UiRenderer ui;

// ==========================================
// 4. ENCODER QUADRATURA SU INTERRUPT IRAM_ATTR
// ==========================================
// Tabella Gray-code in DRAM interna (mai in Flash: sicura anche durante scritture NVS/LittleFS)
DRAM_ATTR static const int8_t ENC_GRAY_TABLE[16] = {
   0, -1, +1,  0,
  +1,  0,  0, -1,
  -1,  0,  0, +1,
   0, +1, -1,  0
};

static portMUX_TYPE s_encMux = portMUX_INITIALIZER_UNLOCKED;
static volatile uint8_t s_encPrevAb      = 0x03;
static volatile int8_t  s_encQuarterAcc  = 0;
static volatile int16_t s_encDetentDelta = 0;
static volatile bool    s_encSwFallEdge  = false;

void IRAM_ATTR onEncoderQuadISR() {
  const uint32_t gpioIn = REG_READ(GPIO_IN_REG);
  const uint8_t clk = (uint8_t)((gpioIn >> ENC_CLK) & 1U);
  const uint8_t dt  = (uint8_t)((gpioIn >> ENC_DT) & 1U);
  const uint8_t ab  = (uint8_t)((clk << 1) | dt);

  portENTER_CRITICAL_ISR(&s_encMux);
  const uint8_t idx = (uint8_t)((s_encPrevAb << 2) | ab);
  s_encPrevAb = ab;
  const int8_t step = ENC_GRAY_TABLE[idx];
  if (step != 0) {
    s_encQuarterAcc = (int8_t)(s_encQuarterAcc + step);
    if (ab == 0x03) {
      if (s_encQuarterAcc >= 2) {
        s_encDetentDelta = (int16_t)(s_encDetentDelta + 1);
        s_encQuarterAcc = 0;
      } else if (s_encQuarterAcc <= -2) {
        s_encDetentDelta = (int16_t)(s_encDetentDelta - 1);
        s_encQuarterAcc = 0;
      }
    } else if (s_encQuarterAcc >= 4) {
      s_encDetentDelta = (int16_t)(s_encDetentDelta + 1);
      s_encQuarterAcc = 0;
    } else if (s_encQuarterAcc <= -4) {
      s_encDetentDelta = (int16_t)(s_encDetentDelta - 1);
      s_encQuarterAcc = 0;
    }
  }
  portEXIT_CRITICAL_ISR(&s_encMux);
}

void IRAM_ATTR onEncoderButtonISR() {
  portENTER_CRITICAL_ISR(&s_encMux);
  s_encSwFallEdge = true;
  portEXIT_CRITICAL_ISR(&s_encMux);
}

// ==========================================
// 5. STATO APPLICAZIONE
// ==========================================
UiState uiState;
UiState prevUiState;
bool needsFullRedraw = true;

unsigned long lastDhtRead    = 0;
unsigned long lastLdrRead    = 0;
unsigned long lastLedAnim    = 0;
unsigned long lastClockPoll  = 0;
unsigned long lastPomoTick   = 0;
unsigned long lastTimerTick  = 0;
unsigned long lastWifiCheck  = 0;
unsigned long lastBreathAnim = 0;
unsigned long touchAnimStartMs = 0;
unsigned long flipAnimStartMs  = 0;
unsigned long lastFlipAnimStep = 0;
uint8_t lastFlipHour = 255;
uint8_t lastFlipMin  = 255;

uint16_t currentFullYear = 2026;
float windDownProgress = 0.0f;
uint8_t lastNonOffLedPreset = LED_PRESET_WARM_BRAUN;

bool isSleeping = false;
unsigned long lastActivityMs = 0;

unsigned long breathPhaseStartMs = 0;
unsigned long breathPausedElapsedMs = 0;

unsigned long swStartMs = 0;
uint32_t swAccumMs = 0;

int smoothLdr = 2000;

bool alarmRinging = false;
unsigned long alarmStartMs = 0;
int8_t activeAlarmSlot = -1;
int lastAlarmTriggerMinOfDay[ALARM_SLOT_COUNT] = {-1, -1, -1};

bool snoozeActive = false;
uint32_t snoozeTargetEpoch = 0;
uint8_t snoozeTargetHour = 0;
uint8_t snoozeTargetMin = 0;
int8_t snoozeSlotIdx = -1;

float preSunriseProgress = 0.0f;
int8_t preSunriseDismissedSlot = -1;
int preSunriseDismissedMinOfDay = -1;

bool timerRinging = false;
unsigned long timerAlertStartMs = 0;

// Google Calendar ("Sveglia Mimo"): promemoria 10 min prima + navigazione QR
static constexpr unsigned long CAL_REMINDER_ANIM_DUR_MS = 2600UL;
bool calReminderAnimActive = false;
unsigned long calReminderAnimStartMs = 0;
uint32_t calNotifiedEpochs[CAL_MAX_EVENTS] = {0};
uint8_t calNotifiedWriteIdx = 0;
bool pairingReturnToAgenda = false;

// Controllo OTA silenzioso periodico in background (rollover-safe via millis())
static constexpr unsigned long OTA_BG_FIRST_DELAY_MS = 60UL * 1000UL;          // 60 s dopo connessione Wi-Fi
static constexpr unsigned long OTA_BG_PERIOD_MS      = 12UL * 3600UL * 1000UL; // 12 ore
static constexpr unsigned long OTA_BG_RETRY_FAIL_MS  = 3600UL * 1000UL;        // 1 ora se rete fallisce
static constexpr unsigned long OTA_BG_DEFER_BUSY_MS  = 120UL * 1000UL;         // 2 min se rete/allarme occupato
bool otaBgArmed = false;
unsigned long otaBgRefMs = 0;
unsigned long otaBgWaitMs = OTA_BG_FIRST_DELAY_MS;

// Factory Reset differito (WebApp / Display hold 2.5s / Boot combo 5s)
bool factoryResetPending = false;
unsigned long factoryResetReqMs = 0;
unsigned long factoryResetDelayMs = 0;

// Pulsante encoder
bool btnPressed = false;
bool longPressHandled = false;
bool btnConsumedForWake = false;
unsigned long btnDownTime = 0;
int clickCount = 0;
unsigned long lastReleaseTime = 0;

// Sensore Touch superiore TTP223 (GPIO 4)
bool touchPressed = false;
bool touchLongHandled = false;
bool touchDismissedAlert = false;
bool touchAlertActive = false;
bool touchConsumedForWake = false;
unsigned long touchDownTime = 0;

// Gestione cambio rete Wi-Fi non bloccante + fallback automatico
enum WifiSwitchState : uint8_t {
  WSM_IDLE = 0,
  WSM_DELAY_BEFORE_CONNECT,
  WSM_CONNECTING_NEW,
  WSM_FALLBACK_PREV,
  WSM_FALLBACK_AP
};

WifiSwitchState wsmState = WSM_IDLE;
unsigned long wsmStateMs = 0;
bool wsmHadPrev = false;
char wsmPrevSsid[33] = "";
char wsmPrevPass[65] = "";
char lastGoodSsid[33] = "";
char lastGoodPass[65] = "";
char currentConnectedSsid[33] = "";
char wsmStatusMsg[48] = "";

static void wifiBeginSafe(const char* ssid, const char* pass) {
  if (pass && pass[0] != '\0') {
    WiFi.begin(ssid, pass);
  } else {
    WiFi.begin(ssid);
  }
}

static bool connectSavedWifiAtBoot() {
  const uint8_t cnt = (appCfg.wifiNetCount <= WIFI_MAX_NETWORKS) ? appCfg.wifiNetCount : WIFI_MAX_NETWORKS;
  if (cnt == 0) return false;

  const uint8_t startIdx = (appCfg.wifiActiveIdx < cnt) ? appCfg.wifiActiveIdx : 0;
  WiFi.mode(WIFI_STA);

  for (uint8_t step = 0; step < cnt; ++step) {
    const uint8_t idx = (uint8_t)((startIdx + step) % cnt);
    const char* ssid = appCfg.wifiNets[idx].ssid;
    const char* pass = appCfg.wifiNets[idx].pass;
    if (ssid[0] == '\0') continue;

    Serial.printf("[Boot] Tentativo Wi-Fi %u/%u: '%s'\n", (unsigned)(step + 1U), (unsigned)cnt, ssid);
    WiFi.disconnect(false, false);
    wifiBeginSafe(ssid, pass);

    const unsigned long t0 = millis();
    while (WiFi.status() != WL_CONNECTED && (millis() - t0) < 7500UL) {
      delay(100);
    }

    if (WiFi.status() == WL_CONNECTED) {
      if (appCfg.wifiActiveIdx != idx) {
        appCfg.wifiActiveIdx = idx;
        ConfigManager::syncActiveWifiFields(appCfg);
        configMgr.save(appCfg);
      }
      strncpy(lastGoodSsid, ssid, sizeof(lastGoodSsid) - 1);
      lastGoodSsid[sizeof(lastGoodSsid) - 1] = '\0';
      strncpy(lastGoodPass, pass, sizeof(lastGoodPass) - 1);
      lastGoodPass[sizeof(lastGoodPass) - 1] = '\0';
      strncpy(currentConnectedSsid, ssid, sizeof(currentConnectedSsid) - 1);
      currentConnectedSsid[sizeof(currentConnectedSsid) - 1] = '\0';
      Serial.printf("[Boot] Connesso a '%s' (IP=%s, RSSI=%d dBm)\n",
                    ssid, WiFi.localIP().toString().c_str(), (int)WiFi.RSSI());
      return true;
    }
  }
  return false;
}

static void startWifiSwitchDeferred(unsigned long now) {
  if (lastGoodSsid[0] != '\0') {
    wsmHadPrev = true;
    strncpy(wsmPrevSsid, lastGoodSsid, sizeof(wsmPrevSsid) - 1);
    wsmPrevSsid[sizeof(wsmPrevSsid) - 1] = '\0';
    strncpy(wsmPrevPass, lastGoodPass, sizeof(wsmPrevPass) - 1);
    wsmPrevPass[sizeof(wsmPrevPass) - 1] = '\0';
  } else {
    wsmHadPrev = false;
    wsmPrevSsid[0] = '\0';
    wsmPrevPass[0] = '\0';
  }
  wsmState = WSM_DELAY_BEFORE_CONNECT;
  wsmStateMs = now;
  snprintf(wsmStatusMsg, sizeof(wsmStatusMsg), "Cambio rete in corso...");
}

static void updateWifiStateMachine(unsigned long now) {
  switch (wsmState) {
    case WSM_IDLE:
      return;

    case WSM_DELAY_BEFORE_CONNECT:
      // Attende 800 ms non bloccanti per lasciare inviare la risposta HTTP 200 al browser
      if (now - wsmStateMs < 800UL) return;
      WiFi.scanDelete();
      if (appCfg.wifiNetCount == 0 || appCfg.wifiSsid[0] == '\0') {
        wsmState = WSM_FALLBACK_AP;
        return;
      }
      Serial.printf("[WiFi] Cambio rete verso '%s'...\n", appCfg.wifiSsid);
      WiFi.mode(uiState.apMode ? WIFI_AP_STA : WIFI_STA);
      WiFi.disconnect(false, false);
      wifiBeginSafe(appCfg.wifiSsid, appCfg.wifiPass);
      wsmState = WSM_CONNECTING_NEW;
      wsmStateMs = now;
      snprintf(wsmStatusMsg, sizeof(wsmStatusMsg), "Connessione a %.28s...", appCfg.wifiSsid);
      return;

    case WSM_CONNECTING_NEW:
      if (WiFi.status() == WL_CONNECTED) {
        if (uiState.apMode) {
          webPortal.stopCaptivePortal();
          WiFi.mode(WIFI_STA);
        }
        uiState.apMode = false;
        uiState.wifiConnected = true;
        strncpy(lastGoodSsid, appCfg.wifiSsid, sizeof(lastGoodSsid) - 1);
        lastGoodSsid[sizeof(lastGoodSsid) - 1] = '\0';
        strncpy(lastGoodPass, appCfg.wifiPass, sizeof(lastGoodPass) - 1);
        lastGoodPass[sizeof(lastGoodPass) - 1] = '\0';
        strncpy(currentConnectedSsid, appCfg.wifiSsid, sizeof(currentConnectedSsid) - 1);
        currentConnectedSsid[sizeof(currentConnectedSsid) - 1] = '\0';
        webPortal.startStationMode();
        configTzTime(TZ_INFO, "pool.ntp.org", "time.nist.gov");
        weatherSvc.begin();
        weatherSvc.requestRefresh();
        calendarSvc.requestRefresh();
        updateIpString();
        needsFullRedraw = true;
        snprintf(wsmStatusMsg, sizeof(wsmStatusMsg), "Connesso (%s)", uiState.ipStr);
        Serial.printf("[WiFi] Connesso a '%s' (IP=%s)\n", appCfg.wifiSsid, uiState.ipStr);
        wsmState = WSM_IDLE;
        return;
      }
      if (now - wsmStateMs >= 12000UL) {
        Serial.printf("[WiFi] Connessione fallita per '%s' (timeout o password errata)\n", appCfg.wifiSsid);
        if (wsmHadPrev && wsmPrevSsid[0] != '\0' && strcmp(wsmPrevSsid, appCfg.wifiSsid) != 0) {
          Serial.printf("[WiFi] Fallback verso rete precedente '%s'...\n", wsmPrevSsid);
          WiFi.disconnect(false, false);
          wifiBeginSafe(wsmPrevSsid, wsmPrevPass);
          wsmState = WSM_FALLBACK_PREV;
          wsmStateMs = now;
          snprintf(wsmStatusMsg, sizeof(wsmStatusMsg), "Fallback su %.28s...", wsmPrevSsid);
        } else {
          wsmState = WSM_FALLBACK_AP;
        }
      }
      return;

    case WSM_FALLBACK_PREV:
      if (WiFi.status() == WL_CONNECTED) {
        if (uiState.apMode) {
          webPortal.stopCaptivePortal();
          WiFi.mode(WIFI_STA);
        }
        uiState.apMode = false;
        uiState.wifiConnected = true;
        strncpy(currentConnectedSsid, wsmPrevSsid, sizeof(currentConnectedSsid) - 1);
        currentConnectedSsid[sizeof(currentConnectedSsid) - 1] = '\0';
        // Ripristina come preferita se ancora presente tra le reti salvate
        if (ConfigManager::selectWifiNetwork(appCfg, wsmPrevSsid)) {
          configMgr.save(appCfg);
        }
        webPortal.startStationMode();
        updateIpString();
        needsFullRedraw = true;
        snprintf(wsmStatusMsg, sizeof(wsmStatusMsg), "Fallback OK (%s)", uiState.ipStr);
        Serial.printf("[WiFi] Fallback riuscito su '%s' (IP=%s)\n", wsmPrevSsid, uiState.ipStr);
        wsmState = WSM_IDLE;
        return;
      }
      if (now - wsmStateMs >= 10000UL) {
        Serial.println("[WiFi] Anche la rete precedente non risponde -> AP Setup");
        wsmState = WSM_FALLBACK_AP;
      }
      return;

    case WSM_FALLBACK_AP:
      WiFi.disconnect(false, false);
      uiState.wifiConnected = false;
      uiState.apMode = true;
      currentConnectedSsid[0] = '\0';
      webPortal.startCaptivePortal();
      updateIpString();
      needsFullRedraw = true;
      snprintf(wsmStatusMsg, sizeof(wsmStatusMsg), "AP attivo: SvegliaMimo-Setup");
      Serial.println("[WiFi] Fallback AP attivo: SvegliaMimo-Setup (192.168.4.1)");
      wsmState = WSM_IDLE;
      return;
  }
}

// ==========================================
// 6. DIAGNOSTICA BOOT, AUDIO, BACKLIGHT & SLEEP
// ==========================================
static const char* resetReasonToStr(esp_reset_reason_t r) {
  switch (r) {
    case ESP_RST_POWERON:   return "POWERON";
    case ESP_RST_EXT:       return "EXT_PIN";
    case ESP_RST_SW:        return "SW_RESTART";
    case ESP_RST_PANIC:     return "PANIC_EXCEPTION";
    case ESP_RST_INT_WDT:   return "INTERRUPT_WDT";
    case ESP_RST_TASK_WDT:  return "TASK_WDT";
    case ESP_RST_WDT:       return "OTHER_WDT";
    case ESP_RST_DEEPSLEEP: return "DEEPSLEEP";
    case ESP_RST_BROWNOUT:  return "BROWNOUT_5V_3V3";
    case ESP_RST_SDIO:      return "SDIO";
    default:                return "UNKNOWN";
  }
}

inline void hapticRotate(unsigned long now) {
  buzzer.playClick(now, appCfg.buzzerEnabled, uiState.nightActive);
}

inline void hapticClick(unsigned long now) {
  buzzer.playConfirm(now, appCfg.buzzerEnabled, uiState.nightActive);
}

inline void beepPomoDone(unsigned long now) {
  buzzer.playPomoDone(now, appCfg.buzzerEnabled, uiState.nightActive);
}

void triggerTouchAnim(unsigned long now) {
  uiState.touchAnimActive = true;
  uiState.touchAnimPct    = 0;
  touchAnimStartMs        = now;
}

void updateTouchAnim(unsigned long now) {
  if (!uiState.touchAnimActive) return;
  const unsigned long dt = now - touchAnimStartMs;
  if (dt >= TOUCH_ANIM_DUR_MS) {
    uiState.touchAnimActive = false;
    uiState.touchAnimPct    = 100;
  } else {
    uiState.touchAnimPct = (uint8_t)((dt * 100UL) / TOUCH_ANIM_DUR_MS);
  }
}

void updateFlipAnim(unsigned long now) {
  if (!uiState.flipAnimActive) return;
  const unsigned long dt = now - flipAnimStartMs;
  if (dt >= FLIP_ANIM_DUR_MS) {
    uiState.flipAnimActive = false;
    uiState.flipAnimPct    = 100;
    uiState.flipAnimMask   = 0;
  } else if (now - lastFlipAnimStep >= 22UL) {
    lastFlipAnimStep = now;
    uiState.flipAnimPct = (uint8_t)((dt * 100UL) / FLIP_ANIM_DUR_MS);
  }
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
  // Sicurezza alimentazione 5V anti-brownout durante download/flash OTA remoto
  if (otaSvc.isDownloading()) {
    strip.setBrightness(0);
    strip.clear();
    strip.show();
    return;
  }

  LedRenderContext ctx;
  ctx.alarmRinging       = alarmRinging;
  ctx.alarmStartMs       = alarmStartMs;
  ctx.alarmHasPreSunrise = (appCfg.alarmSunriseMin > 0);
  ctx.preSunriseProgress = preSunriseProgress;
  ctx.timerRinging       = timerRinging;
  ctx.isSleeping         = isSleeping;
  ctx.nightActive        = uiState.nightActive;
  ctx.speedtestActive    = speedtestSvc.isRunning();
  ctx.breathActive       = (uiState.subPage == SUB_BREATH && uiState.breathRunning);
  ctx.breathStep         = uiState.breathStep;
  if (!ctx.breathActive && calReminderAnimActive && !isSleeping && !uiState.nightActive) {
    const unsigned long dt = now - calReminderAnimStartMs;
    if (dt < CAL_REMINDER_ANIM_DUR_MS) {
      // Due cicli morbidi di respiro ambra/arancio sui 13 LED per il promemoria -10 min
      const float phase = ((float)dt / (float)CAL_REMINDER_ANIM_DUR_MS) * 12.5663706f; // 4*PI
      const float wave  = 0.5f - 0.5f * cosf(phase);
      ctx.breathActive  = true;
      ctx.breathStep    = (uint8_t)(wave * 100.0f + 0.5f);
    }
  }
  ctx.pomoRunning      = uiState.pomoRunning;
  ctx.pomoPhase        = uiState.pomoPhase;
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
// 7. SINCRONIZZAZIONE STATO UI <-> CONFIG
// ==========================================
void syncUiFromConfig() {
  if (appCfg.ledPreset != LED_PRESET_OFF && appCfg.ledPreset < LED_PRESET_COUNT) {
    lastNonOffLedPreset = appCfg.ledPreset;
  }
  uiState.darkMode       = appCfg.darkMode;
  uiState.watchface      = (appCfg.watchface < WF_COUNT) ? appCfg.watchface : (uint8_t)WF_BRAUN;
  uiState.buzzerEnabled  = appCfg.buzzerEnabled;
  uiState.buzzerTone     = appCfg.buzzerTone;
  uiState.screenTimeout  = appCfg.screenTimeout;
  uiState.autoBrightness = appCfg.autoBrightness;
  uiState.tftRotation    = appCfg.tftRotation;
  uiState.ledPreset      = appCfg.ledPreset;
  uiState.ledBrightness  = appCfg.ledBrightness;
  uiState.ledCustomR      = appCfg.ledCustomR;
  uiState.ledCustomG      = appCfg.ledCustomG;
  uiState.ledCustomB      = appCfg.ledCustomB;
  for (uint8_t i = 0; i < ALARM_SLOT_COUNT; ++i) {
    uiState.alarms[i] = appCfg.alarms[i];
  }
  uiState.alarmSnoozeMin  = appCfg.alarmSnoozeMin;
  uiState.alarmSunriseMin = appCfg.alarmSunriseMin;
  uiState.calReminder10m  = appCfg.calReminder10m;
  uiState.pomoMinutes     = appCfg.pomoMinutes;
  uiState.pomoCycles      = appCfg.pomoCycles;
  uiState.pomoShortBreak  = appCfg.pomoShortBreak;
  uiState.pomoLongBreak   = appCfg.pomoLongBreak;
  uiState.pomoLongEvery   = appCfg.pomoLongEvery;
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
  Adafruit_NeoPixel cleaner(24, LED_PIN, NEO_GRB + NEO_KHZ800);
  cleaner.begin();
  cleaner.clear();
  cleaner.show();
  delay(5);
}

// ==========================================
// 7B. FACTORY RESET COMPLETO (NVS + WIFI + GOOGLE CALENDAR)
// ==========================================
void performFactoryReset() {
  Serial.println("[Reset] Avvio Factory Reset ai dati di fabbrica...");

  isSleeping = false;
  setBacklightDuty(220);
  alarmRinging = false;
  timerRinging = false;
  uiState.alarmRinging = false;
  uiState.timerRinging = false;
  buzzer.stop();

  // Porta i 13 LED a stato neutro/spento
  strip.setBrightness(0);
  strip.clear();
  strip.show();

  ui.drawFactoryResetProgress(tft, appCfg.darkMode, "Arresto servizi...", 0.15f);

  // Evita conflitti con task di rete o scansioni Wi-Fi in volo
  WiFi.scanDelete();
  const unsigned long waitStart = millis();
  while ((weatherSvc.isBusy() || speedtestSvc.isRunning() || calendarSvc.isBusy()) &&
         (millis() - waitStart) < 1500UL) {
    delay(25);
  }

  // Scollega Google Calendar sul Cloudflare Worker se configurato e online in STA
  bool cloudUnlinked = true;
  if (CalendarService::isConfigured()) {
    if (!uiState.apMode && WiFi.status() == WL_CONNECTED) {
      ui.drawFactoryResetProgress(tft, appCfg.darkMode, "Scollegamento calendario...", 0.42f);
      cloudUnlinked = calendarSvc.disconnectNow(5500UL);
    } else {
      cloudUnlinked = false;
    }
  }

  // Pulizia integrale NVS ("deskclock_v1"), archivio LittleFS e credenziali ESP-IDF Wi-Fi
  ui.drawFactoryResetProgress(tft, appCfg.darkMode, "Pulizia memoria NVS...", 0.72f);
  const bool needPendingUnpair = CalendarService::isConfigured() && !cloudUnlinked;
  configMgr.factoryResetNvs(needPendingUnpair);
  statsLogger.clearAll();
  WiFi.disconnect(true, true);

  if (needPendingUnpair) {
    Serial.println("[Reset] Offline: salvato calUnpairPending=true in NVS");
    ui.drawFactoryResetProgress(tft, appCfg.darkMode,
                                "Offline: scollega al prox Wi-Fi", 0.90f,
                                "Calendario verra scollegato online");
    delay(1500);
  }

  ui.drawFactoryResetProgress(tft, appCfg.darkMode, "Riavvio in corso...", 1.0f);
  Serial.println("[Reset] Factory Reset completato. Riavvio in modalita AP...");
  delay(350);
  ESP.restart();
}

// ==========================================
// 8. BOX BREATHING (4-4-4-4)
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
// 9. ORA, SVEGLIA PRO (3 SLOT / SNOOZE / ALBA), TIMER, NOTTE & POMODORO
// ==========================================
void resetPomodoro(unsigned long now) {
  uiState.pomoRunning       = false;
  uiState.pomoEditMode      = false;
  uiState.pomoPhase         = POMO_FOCUS;
  uiState.pomoCycleIdx      = 1;
  uiState.pomoPhaseTotalSec = (int)appCfg.pomoMinutes * 60;
  uiState.pomoSecondsLeft   = uiState.pomoPhaseTotalSec;
  updateLeds(now);
}

static void disableAlarmSlotIfOneShot(int8_t slotIdx) {
  if (slotIdx < 0 || slotIdx >= (int8_t)ALARM_SLOT_COUNT) return;
  if (appCfg.alarms[slotIdx].enabled && appCfg.alarms[slotIdx].daysMask == ALARM_DAYS_ONCE) {
    appCfg.alarms[slotIdx].enabled = false;
    configMgr.save(appCfg);
    syncUiFromConfig();
  }
}

bool dismissPreSunriseIfActive(unsigned long now) {
  if (preSunriseProgress <= 0.0f || alarmRinging) return false;
  const NextAlarmInfo nxt = ConfigManager::findNextAlarm(
      appCfg, uiState.hasValidTime, uiState.wday, uiState.hour, uiState.minute, uiState.second);
  if (nxt.found) {
    preSunriseDismissedSlot     = (int8_t)nxt.slotIdx;
    preSunriseDismissedMinOfDay = (int)nxt.hour * 60 + (int)nxt.minute;
  }
  preSunriseProgress = 0.0f;
  updateLeds(now);
  return true;
}

void triggerAlarmStart(unsigned long now, int8_t slotIdx, bool fromSnooze) {
  alarmRinging = true;
  uiState.alarmRinging = true;
  activeAlarmSlot = slotIdx;
  alarmStartMs = now;
  preSunriseProgress = 0.0f;
  if (!fromSnooze) {
    snoozeActive = false;
    snoozeTargetEpoch = 0;
    snoozeSlotIdx = -1;
    uiState.snoozeActive = false;
  }
  wakeScreen(now);
  buzzer.startAlert(appCfg.buzzerTone, now);
  updateLeds(now);
  needsFullRedraw = true;
  fireWebhookIfEnabled(appCfg.whAlarmStart, "alarm_start",
                       (int)uiState.hour * 100 + (int)uiState.minute);
}

void snoozeAlarm(unsigned long now) {
  if (!alarmRinging) return;
  if (appCfg.alarmSnoozeMin == 0) {
    // Snooze disattivato: spegnimento definitivo
    alarmRinging = false;
    uiState.alarmRinging = false;
    disableAlarmSlotIfOneShot(activeAlarmSlot);
    activeAlarmSlot = -1;
    if (!timerRinging) buzzer.stop();
    needsFullRedraw = true;
    updateBacklight();
    updateLeds(now);
    return;
  }

  alarmRinging = false;
  uiState.alarmRinging = false;
  if (!timerRinging) {
    buzzer.stop();
  }

  const uint32_t addSec = (uint32_t)appCfg.alarmSnoozeMin * 60UL;
  const uint32_t baseEp = (uiState.currentEpoch > 1700000000U) ? uiState.currentEpoch : (uint32_t)time(nullptr);
  snoozeActive = true;
  snoozeTargetEpoch = baseEp + addSec;
  snoozeSlotIdx = activeAlarmSlot;
  activeAlarmSlot = -1;

  time_t tTarget = (time_t)snoozeTargetEpoch;
  struct tm tmT;
  if (localtime_r(&tTarget, &tmT)) {
    snoozeTargetHour = (uint8_t)(tmT.tm_hour % 24);
    snoozeTargetMin  = (uint8_t)(tmT.tm_min % 60);
  } else {
    const uint16_t totMin = (uint16_t)((uiState.hour * 60U + uiState.minute + appCfg.alarmSnoozeMin) % 1440U);
    snoozeTargetHour = (uint8_t)(totMin / 60U);
    snoozeTargetMin  = (uint8_t)(totMin % 60U);
  }
  uiState.snoozeActive = true;
  uiState.snoozeHour   = snoozeTargetHour;
  uiState.snoozeMinute = snoozeTargetMin;

  Serial.printf("[Alarm] Snooze +%um -> %02u:%02u\n",
                (unsigned)appCfg.alarmSnoozeMin, (unsigned)snoozeTargetHour, (unsigned)snoozeTargetMin);
  needsFullRedraw = true;
  updateBacklight();
  updateLeds(now);
}

void stopAlarmDefinitive(unsigned long now) {
  const bool hadSomething = alarmRinging || snoozeActive;
  if (!hadSomething) return;

  const int8_t slotToCheck = alarmRinging ? activeAlarmSlot : snoozeSlotIdx;
  alarmRinging = false;
  uiState.alarmRinging = false;
  activeAlarmSlot = -1;

  snoozeActive = false;
  snoozeTargetEpoch = 0;
  snoozeSlotIdx = -1;
  uiState.snoozeActive = false;

  disableAlarmSlotIfOneShot(slotToCheck);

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
  if (alarmRinging) {
    stopAlarmDefinitive(now);
  }
  if (timerRinging) {
    stopTimerAlert(now);
  }
  wakeScreen(now);
  return true;
}

static bool isOtherNetBusyForOta() {
  return speedtestSvc.isRunning() || calendarSvc.isBusy() || weatherSvc.isBusy() ||
         (wsmState != WSM_IDLE) || webPortal.isWifiScanPending();
}

void startOtaInstallSafe(unsigned long now) {
  stopAnyActiveAlert(now);
  if (snoozeActive) {
    stopAlarmDefinitive(now);
  }
  preSunriseProgress = 0.0f;
  buzzer.stop();
  wakeScreen(now);

  // Spegne subito i 13 LED prima del picco Wi-Fi + scrittura Flash (anti-brownout 5V)
  strip.setBrightness(0);
  strip.clear();
  strip.show();

  const bool started = otaSvc.requestInstall(uiState.wifiConnected, uiState.apMode, isOtherNetBusyForOta());
  uiState.ota = otaSvc.getData();
  if (started) {
    uiState.subPage    = SUB_OTA;
    uiState.subCursor  = 0;
    uiState.subEditing = false;
    uiState.otaHoldPct = 0;
    needsFullRedraw    = true;
  } else {
    updateLeds(now);
  }
}

static bool wasCalendarEventNotified(uint32_t startEpoch) {
  if (startEpoch == 0U) return true;
  for (uint8_t i = 0; i < CAL_MAX_EVENTS; ++i) {
    if (calNotifiedEpochs[i] == startEpoch) return true;
  }
  return false;
}

static void markCalendarEventNotified(uint32_t startEpoch) {
  calNotifiedEpochs[calNotifiedWriteIdx] = startEpoch;
  calNotifiedWriteIdx = (uint8_t)((calNotifiedWriteIdx + 1U) % CAL_MAX_EVENTS);
}

static void checkCalendarReminders(unsigned long now) {
  if (!appCfg.calReminder10m || !uiState.calendar.configured || !uiState.calendar.paired) {
    return;
  }
  const uint32_t nowEp = (uiState.currentEpoch > 1700000000U)
                             ? uiState.currentEpoch
                             : uiState.calendar.serverTime;
  if (nowEp <= 1700000000U) return;

  const uint8_t cnt = (uiState.calendar.eventCount <= CAL_MAX_EVENTS)
                          ? uiState.calendar.eventCount
                          : CAL_MAX_EVENTS;
  for (uint8_t i = 0; i < cnt; ++i) {
    const CalendarEvent& ev = uiState.calendar.events[i];
    if (ev.allDay || ev.startEpoch <= nowEp) continue;
    const uint32_t diff = ev.startEpoch - nowEp;
    // Finestra 10 minuti prima (520..600 s) con deduplica per startEpoch
    if (diff <= 600U && diff >= 520U && !wasCalendarEventNotified(ev.startEpoch)) {
      markCalendarEventNotified(ev.startEpoch);
      if (!uiState.nightActive && !alarmRinging && !timerRinging) {
        calReminderAnimActive = true;
        calReminderAnimStartMs = now;
        hapticClick(now); // Micro-tick discreto su esp_timer (rispetta buzzerEnabled e nightActive)
        updateLeds(now);
        Serial.printf("[Calendar] Promemoria 10m prima: '%s'\n", ev.title);
      }
    }
  }
}

void pollClockAndAlarm(unsigned long now) {
  struct tm timeinfo;
  if (getLocalTime(&timeinfo, 0)) {
    uiState.hasValidTime = true;
    const time_t epNow = time(nullptr);
    uiState.currentEpoch = (epNow > 0) ? (uint32_t)epNow : 0U;
    currentFullYear = (uint16_t)(timeinfo.tm_year + 1900);
    uiState.hour   = (uint8_t)timeinfo.tm_hour;
    uiState.minute = (uint8_t)timeinfo.tm_min;
    uiState.second = (uint8_t)timeinfo.tm_sec;
    uiState.wday   = (uint8_t)timeinfo.tm_wday;
    uiState.mday   = (uint8_t)timeinfo.tm_mday;
    uiState.mon    = (uint8_t)timeinfo.tm_mon;

    // Trigger animazione non bloccante Flip Clock su cambio HH o MM
    if (lastFlipHour != 255U &&
        (uiState.hour != lastFlipHour || uiState.minute != lastFlipMin)) {
      if (appCfg.watchface == WF_FLIP && !isSleeping &&
          uiState.subPage == SUB_NONE && uiState.page == PAGE_CLOCK) {
        uiState.flipPrevHour   = lastFlipHour;
        uiState.flipPrevMin    = lastFlipMin;
        uiState.flipAnimMask   = (uint8_t)(((uiState.hour != lastFlipHour) ? 1U : 0U) |
                                           ((uiState.minute != lastFlipMin) ? 2U : 0U));
        uiState.flipAnimActive = true;
        uiState.flipAnimPct    = 0;
        flipAnimStartMs        = now;
        lastFlipAnimStep       = now;
      }
    }
    lastFlipHour = uiState.hour;
    lastFlipMin  = uiState.minute;

    uiState.nightActive = ConfigManager::isInNightWindow(appCfg, uiState.hour);
    windDownProgress = ConfigManager::calcWindDownProgress(
        appCfg, true, uiState.hour, uiState.minute, uiState.second);
    uiState.windDownActive = (windDownProgress > 0.0f);

    // 1. Verifica scatto Snooze attivo
    if (snoozeActive && !alarmRinging && uiState.currentEpoch >= snoozeTargetEpoch) {
      const int8_t snzSlot = snoozeSlotIdx;
      snoozeActive = false;
      snoozeTargetEpoch = 0;
      snoozeSlotIdx = -1;
      uiState.snoozeActive = false;
      triggerAlarmStart(now, snzSlot, true);
    }

    // 2. Verifica scatto dei 3 slot Sveglia Pro
    const int minOfDay = (int)uiState.hour * 60 + (int)uiState.minute;
    if (!alarmRinging) {
      for (uint8_t i = 0; i < ALARM_SLOT_COUNT; ++i) {
        const AlarmSlot& sl = appCfg.alarms[i];
        if (!sl.enabled) continue;
        const bool dayMatch = (sl.daysMask == ALARM_DAYS_ONCE) ||
                              ((sl.daysMask & (1U << uiState.wday)) != 0U);
        if (dayMatch && uiState.hour == sl.hour && uiState.minute == sl.minute &&
            lastAlarmTriggerMinOfDay[i] != minOfDay) {
          lastAlarmTriggerMinOfDay[i] = minOfDay;
          if (preSunriseDismissedSlot == (int8_t)i && preSunriseDismissedMinOfDay == minOfDay) {
            preSunriseDismissedSlot = -1;
            preSunriseDismissedMinOfDay = -1;
          }
          triggerAlarmStart(now, (int8_t)i, false);
          break;
        }
      }
    }
  } else {
    uiState.hasValidTime = false;
    uiState.currentEpoch = 0U;
    uiState.second = (uint8_t)((now / 1000UL) % 60UL);
    uiState.nightActive = false;
    windDownProgress = 0.0f;
    uiState.windDownActive = false;
  }

  // 3. Calcola prossima sveglia attiva e alba anticipata (pre-sunrise)
  const NextAlarmInfo nextAlr = ConfigManager::findNextAlarm(
      appCfg, uiState.hasValidTime, uiState.wday, uiState.hour, uiState.minute, uiState.second);
  uiState.hasNextAlarm    = nextAlr.found;
  uiState.nextAlarmHour   = nextAlr.hour;
  uiState.nextAlarmMinute = nextAlr.minute;
  uiState.snoozeActive    = snoozeActive;
  uiState.snoozeHour      = snoozeTargetHour;
  uiState.snoozeMinute    = snoozeTargetMin;

  if (!alarmRinging && !snoozeActive && appCfg.alarmSunriseMin > 0 && uiState.hasValidTime &&
      nextAlr.found && nextAlr.secondsUntil > 0UL &&
      nextAlr.secondsUntil <= (uint32_t)appCfg.alarmSunriseMin * 60UL) {
    const int targetMin = (int)nextAlr.hour * 60 + (int)nextAlr.minute;
    if (preSunriseDismissedSlot == (int8_t)nextAlr.slotIdx &&
        preSunriseDismissedMinOfDay == targetMin) {
      preSunriseProgress = 0.0f;
    } else {
      const float totalSec = (float)appCfg.alarmSunriseMin * 60.0f;
      float prog = 1.0f - ((float)nextAlr.secondsUntil / totalSec);
      if (prog < 0.01f) prog = 0.01f;
      if (prog > 1.0f)  prog = 1.0f;
      preSunriseProgress = prog;
    }
  } else {
    preSunriseProgress = 0.0f;
    if (!nextAlr.found || appCfg.alarmSunriseMin == 0 ||
        nextAlr.secondsUntil > (uint32_t)appCfg.alarmSunriseMin * 60UL) {
      preSunriseDismissedSlot = -1;
      preSunriseDismissedMinOfDay = -1;
    }
  }

  checkCalendarReminders(now);

  if (alarmRinging && (now - alarmStartMs >= 300000UL)) {
    stopAlarmDefinitive(now);
  }
  if (timerRinging && (now - timerAlertStartMs >= 300000UL)) {
    stopTimerAlert(now);
  }
}

// ==========================================
// 10. NAVIGAZIONE ENCODER + UX CONTESTUALE TOUCH (GPIO 4)
// ==========================================
void openPairingSubPage(unsigned long now, bool fromAgenda) {
  pairingReturnToAgenda = fromAgenda;
  calendarSvc.clearJustPaired();
  uiState.subPage = SUB_PAIRING;
  uiState.subCursor = 0;
  uiState.subEditing = false;
  if (CalendarService::isConfigured()) {
    const CalendarData cd = calendarSvc.getData();
    if (!cd.pair.loading && (!cd.pair.active || cd.pair.remainSec < 60U)) {
      calendarSvc.requestPairStart();
    }
  }
  updateLeds(now);
}

void exitSubPage(unsigned long now) {
  if (!alarmRinging && !timerRinging) {
    buzzer.stop();
  }
  if (uiState.subEditing) {
    configMgr.save(appCfg);
  }
  pairingReturnToAgenda = false;
  uiState.breathRunning = false;
  uiState.subPage = SUB_NONE;
  uiState.subEditing = false;
  uiState.subCursor = 0;
  uiState.page = PAGE_MENU;
  updateLeds(now);
  hapticRotate(now);
}

void goHomeDirect(unsigned long now) {
  if (!alarmRinging && !timerRinging) {
    buzzer.stop();
  }
  if (uiState.subEditing) {
    configMgr.save(appCfg);
  }
  uiState.breathRunning = false;
  uiState.subPage = SUB_NONE;
  uiState.subEditing = false;
  uiState.subCursor = 0;
  uiState.pomoEditMode = false;
  uiState.page = PAGE_CLOCK;
  updateLeds(now);
  hapticClick(now);
}

void recordStopwatchLap(unsigned long now) {
  if (uiState.swRunning) {
    uiState.swElapsedMs = swAccumMs + (uint32_t)(now - swStartMs);
  }
  uiState.swLapMs = uiState.swElapsedMs;
  if (uiState.swLapCount < 99) uiState.swLapCount++;
}

void resetStopwatch() {
  uiState.swRunning   = false;
  swAccumMs           = 0;
  uiState.swElapsedMs = 0;
  uiState.swLapMs     = 0;
  uiState.swLapCount  = 0;
}

void handleRotateStep(int dir, unsigned long now) {
  if (otaSvc.isDownloading()) {
    return;
  }
  if (stopAnyActiveAlert(now)) {
    return;
  }
  if (isSleeping) {
    wakeScreen(now);
    return;
  }
  lastActivityMs = now;

  const bool editingTone = (uiState.subPage == SUB_SETTINGS &&
                            uiState.subCursor == 3 && uiState.subEditing);
  if (!editingTone) {
    hapticRotate(now);
  }

  // --- A) PAGINE SECONDARIE ---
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

      case SUB_ALARM: {
        const uint8_t sIdx = (uiState.alarmViewSlot < ALARM_SLOT_COUNT) ? uiState.alarmViewSlot : 0;
        if (uiState.subEditing) {
          if (uiState.subCursor == 2) {
            appCfg.alarms[sIdx].hour = (uint8_t)(((int)appCfg.alarms[sIdx].hour + dir + 24) % 24);
          } else if (uiState.subCursor == 3) {
            appCfg.alarms[sIdx].minute = (uint8_t)(((int)appCfg.alarms[sIdx].minute + dir + 60) % 60);
          } else if (uiState.subCursor == 4) {
            appCfg.alarms[sIdx].daysMask = ConfigManager::stepAlarmDaysPreset(appCfg.alarms[sIdx].daysMask, dir);
          } else if (uiState.subCursor == 5) {
            appCfg.alarmSnoozeMin = ConfigManager::stepSnoozeMin(appCfg.alarmSnoozeMin, dir);
          } else if (uiState.subCursor == 6) {
            appCfg.alarmSunriseMin = ConfigManager::stepSunriseMin(appCfg.alarmSunriseMin, dir);
          }
          syncUiFromConfig();
          pollClockAndAlarm(now);
          updateLeds(now);
        } else {
          uiState.subCursor = (uint8_t)(((int)uiState.subCursor + dir + 8) % 8);
        }
        break;
      }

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
        uiState.subCursor = (uint8_t)(((int)uiState.subCursor + dir + 3) % 3);
        break;

      case SUB_SPEEDTEST:
        uiState.subCursor = (uint8_t)(((int)uiState.subCursor + dir + 2) % 2);
        break;

      case SUB_SETTINGS:
        if (uiState.subEditing) {
          if (uiState.subCursor == 3) {
            appCfg.buzzerTone = (uint8_t)(((int)appCfg.buzzerTone + dir + BUZZ_TONE_COUNT) % BUZZ_TONE_COUNT);
            syncUiFromConfig();
            buzzer.playPreview(appCfg.buzzerTone, now);
          } else if (uiState.subCursor == 4) {
            appCfg.screenTimeout = (uint8_t)(((int)appCfg.screenTimeout + dir + SCR_TO_COUNT) % SCR_TO_COUNT);
            syncUiFromConfig();
          }
        } else {
          uiState.subCursor = (uint8_t)(((int)uiState.subCursor + dir + 11) % 11);
        }
        break;

      case SUB_CALENDAR: {
        const uint32_t refEp = (uiState.currentEpoch > 1700000000U)
                                   ? uiState.currentEpoch
                                   : uiState.calendar.serverTime;
        const uint8_t visCnt = CalendarService::getVisibleEvents(
            uiState.calendar, refEp, nullptr, 0);
        if (visCnt > 0) {
          const int nextIdx = (int)uiState.subCursor + dir;
          uiState.subCursor = (uint8_t)constrain(nextIdx, 0, (int)visCnt - 1);
        } else {
          uiState.subCursor = 0;
        }
        break;
      }

      case SUB_PAIRING:
      case SUB_BREATH:
      case SUB_WEBINFO:
      case SUB_OTA:
      default:
        break;
    }
    return;
  }

  // --- B) POMODORO IN MODIFICA DURATA ---
  if (uiState.page == PAGE_POMODORO && uiState.pomoEditMode) {
    const int nextMin = appCfg.pomoMinutes + dir * 5;
    appCfg.pomoMinutes = (uint8_t)constrain(nextMin, 5, 60);
    uiState.pomoMinutes = appCfg.pomoMinutes;
    uiState.pomoPhase = POMO_FOCUS;
    uiState.pomoCycleIdx = 1;
    uiState.pomoPhaseTotalSec = (int)appCfg.pomoMinutes * 60;
    uiState.pomoSecondsLeft = uiState.pomoPhaseTotalSec;
    return;
  }

  // --- C) MENU 2x2 SU 3 PAGINE ---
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

  // --- D) 4 SCHERMATE PRINCIPALI ---
  uiState.pomoEditMode = false;
  const int nextPage = ((int)uiState.page + dir + (int)PAGE_COUNT) % (int)PAGE_COUNT;
  uiState.page = (Page)nextPage;
  if (uiState.page == PAGE_MENU) {
    uiState.menuCursor = (dir > 0) ? 0 : (uint8_t)(MENU_ITEM_COUNT - 1);
  }
}

void handleSingleClick(unsigned long now) {
  if (otaSvc.isDownloading()) {
    return;
  }
  if (stopAnyActiveAlert(now)) {
    return;
  }
  lastActivityMs = now;

  if (uiState.subPage != SUB_NONE) {
    switch (uiState.subPage) {
      case SUB_LED:
        if (uiState.subCursor == 2) {
          exitSubPage(now);
        } else {
          uiState.subEditing = !uiState.subEditing;
          if (!uiState.subEditing) configMgr.save(appCfg);
          hapticClick(now);
        }
        break;

      case SUB_ALARM: {
        const uint8_t sIdx = (uiState.alarmViewSlot < ALARM_SLOT_COUNT) ? uiState.alarmViewSlot : 0;
        if (uiState.subCursor == 0) {
          uiState.subEditing = false;
          uiState.alarmViewSlot = (uint8_t)((sIdx + 1U) % ALARM_SLOT_COUNT);
          hapticRotate(now);
        } else if (uiState.subCursor == 1) {
          appCfg.alarms[sIdx].enabled = !appCfg.alarms[sIdx].enabled;
          syncUiFromConfig();
          configMgr.save(appCfg);
          pollClockAndAlarm(now);
          updateLeds(now);
          hapticClick(now);
        } else if (uiState.subCursor >= 2 && uiState.subCursor <= 6) {
          uiState.subEditing = !uiState.subEditing;
          if (!uiState.subEditing) {
            configMgr.save(appCfg);
            pollClockAndAlarm(now);
            updateLeds(now);
          }
          hapticClick(now);
        } else {
          exitSubPage(now);
        }
        break;
      }

      case SUB_TIMER:
        if (uiState.subCursor == 0) {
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
          hapticClick(now);
        } else if (uiState.subCursor == 1) {
          uiState.subEditing = false;
          uiState.timerRunning = false;
          uiState.timerTotalSec = (uint32_t)uiState.timerSetMin * 60UL + (uint32_t)uiState.timerSetSec;
          uiState.timerSecLeft  = uiState.timerTotalSec;
          hapticRotate(now);
        } else if (uiState.subCursor == 2 || uiState.subCursor == 3) {
          uiState.subEditing = !uiState.subEditing;
          if (uiState.subEditing) {
            uiState.timerRunning = false;
          }
          hapticClick(now);
        } else {
          exitSubPage(now);
        }
        break;

      case SUB_STOPWATCH:
        if (uiState.subCursor == 0) {
          if (uiState.swRunning) {
            swAccumMs += (uint32_t)(now - swStartMs);
            uiState.swElapsedMs = swAccumMs;
            uiState.swRunning = false;
          } else {
            swStartMs = now;
            uiState.swRunning = true;
          }
          hapticClick(now);
        } else if (uiState.subCursor == 1) {
          if (uiState.swRunning || uiState.swElapsedMs > 0UL) {
            recordStopwatchLap(now);
            hapticRotate(now);
          }
        } else if (uiState.subCursor == 2) {
          resetStopwatch();
          hapticRotate(now);
        } else {
          exitSubPage(now);
        }
        break;

      case SUB_WEATHER:
        if (uiState.subCursor == 0) {
          // Switch vista OGGI <-> 4 GIORNI
          uiState.weatherView = (uiState.weatherView == 0) ? 1 : 0;
          hapticClick(now);
        } else if (uiState.subCursor == 1) {
          weatherSvc.requestRefresh();
          hapticClick(now);
        } else {
          exitSubPage(now);
        }
        break;

      case SUB_BREATH:
        toggleBoxBreathingPause(now);
        hapticRotate(now);
        break;

      case SUB_SPEEDTEST:
        if (uiState.subCursor == 0) {
          if (!speedtestSvc.isRunning() && !calendarSvc.isBusy() && !otaSvc.isBusy() &&
              wsmState == WSM_IDLE && !webPortal.isWifiScanPending()) {
            speedtestSvc.start(uiState.wifiConnected);
            updateLeds(now);
          }
          hapticClick(now);
        } else {
          exitSubPage(now);
        }
        break;

      case SUB_CALENDAR:
        if (!uiState.calendar.configured) {
          exitSubPage(now);
        } else {
          openPairingSubPage(now, true);
          uiState.calendar = calendarSvc.getData();
          hapticClick(now);
        }
        break;

      case SUB_PAIRING:
        if (!uiState.calendar.configured) {
          exitSubPage(now);
        } else if (uiState.calendar.justPaired) {
          calendarSvc.clearJustPaired();
          pairingReturnToAgenda = false;
          uiState.subPage = SUB_CALENDAR;
          uiState.subCursor = 0;
          uiState.calendar = calendarSvc.getData();
          hapticClick(now);
        } else if (!uiState.calendar.pair.active && !uiState.calendar.pair.loading) {
          calendarSvc.requestPairStart();
          uiState.calendar = calendarSvc.getData();
          hapticClick(now);
        } else if (uiState.calendar.paired) {
          pairingReturnToAgenda = false;
          uiState.subPage = SUB_CALENDAR;
          uiState.subCursor = 0;
          hapticClick(now);
        } else {
          calendarSvc.requestPairStart();
          uiState.calendar = calendarSvc.getData();
          hapticClick(now);
        }
        break;

      case SUB_WEBINFO:
        exitSubPage(now);
        break;

      case SUB_FACTORY_RESET:
        // Click rapido: annulla e torna a Opzioni (voce 9 = Reset fabbrica)
        uiState.resetHoldPct = 0;
        uiState.subPage = SUB_SETTINGS;
        uiState.subCursor = 9;
        uiState.subEditing = false;
        hapticRotate(now);
        break;

      case SUB_OTA:
        if (uiState.ota.state == OTA_UP_TO_DATE || uiState.ota.state == OTA_ERROR ||
            uiState.ota.state == OTA_IDLE) {
          otaSvc.requestCheck(uiState.wifiConnected, uiState.apMode, isOtherNetBusyForOta());
          uiState.ota = otaSvc.getData();
          hapticClick(now);
        }
        break;

      case SUB_SETTINGS:
        switch (uiState.subCursor) {
          case 0:
            appCfg.darkMode = !appCfg.darkMode;
            break;
          case 1:
            appCfg.watchface = (uint8_t)((appCfg.watchface + 1U) % WF_COUNT);
            break;
          case 2:
            appCfg.buzzerEnabled = !appCfg.buzzerEnabled;
            break;
          case 3:
            uiState.subEditing = !uiState.subEditing;
            if (uiState.subEditing) {
              buzzer.playPreview(appCfg.buzzerTone, now);
            } else {
              buzzer.stop();
              configMgr.save(appCfg);
              hapticClick(now);
            }
            syncUiFromConfig();
            return;
          case 4:
            uiState.subEditing = !uiState.subEditing;
            if (!uiState.subEditing) {
              configMgr.save(appCfg);
            }
            syncUiFromConfig();
            hapticClick(now);
            return;
          case 5:
            appCfg.autoBrightness = !appCfg.autoBrightness;
            break;
          case 6:
            appCfg.tftRotation = (appCfg.tftRotation == 1) ? 3 : 1;
            tft.setRotation(appCfg.tftRotation);
            needsFullRedraw = true;
            break;
          case 7:
            appCfg.calReminder10m = !appCfg.calReminder10m;
            break;
          case 8:
            uiState.subPage = SUB_OTA;
            uiState.subCursor = 0;
            uiState.subEditing = false;
            uiState.otaHoldPct = 0;
            if (otaSvc.getData().state == OTA_IDLE) {
              otaSvc.requestCheck(uiState.wifiConnected, uiState.apMode, isOtherNetBusyForOta());
            }
            uiState.ota = otaSvc.getData();
            hapticClick(now);
            return;
          case 9:
            uiState.subPage = SUB_FACTORY_RESET;
            uiState.subCursor = 0;
            uiState.subEditing = false;
            uiState.resetHoldPct = 0;
            hapticClick(now);
            return;
          case 10:
          default:
            exitSubPage(now);
            return;
        }
        syncUiFromConfig();
        configMgr.save(appCfg);
        updateBacklight();
        updateLeds(now);
        hapticClick(now);
        break;

      default:
        exitSubPage(now);
        break;
    }
    return;
  }

  // --- SCHERMATE PRINCIPALI ---
  if (uiState.page == PAGE_POMODORO) {
    if (uiState.pomoEditMode) {
      uiState.pomoEditMode = false;
      configMgr.save(appCfg);
      hapticClick(now);
    } else {
      uiState.pomoRunning = !uiState.pomoRunning;
      lastPomoTick = now;
      hapticClick(now);
      updateLeds(now);
      if (uiState.pomoRunning && uiState.pomoPhase == POMO_FOCUS) {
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
      if (!speedtestSvc.isRunning() && !calendarSvc.isBusy() && !otaSvc.isBusy() &&
          wsmState == WSM_IDLE && !webPortal.isWifiScanPending()) {
        speedtestSvc.start(uiState.wifiConnected);
        updateLeds(now);
      }
    } else if (target == SUB_PAIRING) {
      openPairingSubPage(now, false);
    } else {
      uiState.subPage = target;
      uiState.subCursor = 0;
      uiState.subEditing = false;
    }
    hapticClick(now);
  } else {
    hapticRotate(now);
    uiState.page = PAGE_POMODORO;
  }
}

void handleDoubleClick(unsigned long now) {
  if (otaSvc.isDownloading()) {
    return;
  }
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
    hapticClick(now);
    updateLeds(now);
  }
}

void handleLongPress(unsigned long now) {
  if (otaSvc.isDownloading()) {
    return;
  }
  if (stopAnyActiveAlert(now)) {
    return;
  }
  lastActivityMs = now;
  if (uiState.subPage == SUB_OTA) {
    uiState.otaHoldPct = 0;
    uiState.subPage = SUB_SETTINGS;
    uiState.subCursor = 8;
    uiState.subEditing = false;
    hapticRotate(now);
  } else if (uiState.subPage != SUB_NONE) {
    exitSubPage(now);
  } else {
    appCfg.darkMode = !appCfg.darkMode;
    syncUiFromConfig();
    configMgr.save(appCfg);
    hapticClick(now);
    updateLeds(now);
  }
}

// Azione contestuale breve del pulsante Touch superiore (GPIO 4)
void handleContextualTouchTap(unsigned long now) {
  if (uiState.subPage != SUB_NONE) {
    switch (uiState.subPage) {
      case SUB_WEATHER:
        // Switch rapido OGGI <-> PROSSIMI 4 GIORNI
        uiState.weatherView = (uiState.weatherView == 0) ? 1 : 0;
        hapticClick(now);
        break;

      case SUB_STOPWATCH:
        if (uiState.swRunning) {
          recordStopwatchLap(now);
          hapticClick(now);
        } else if (uiState.swElapsedMs > 0UL) {
          resetStopwatch();
          hapticClick(now);
        } else {
          goHomeDirect(now);
        }
        break;

      case SUB_TIMER:
        if (!uiState.timerRunning && uiState.timerSecLeft != uiState.timerTotalSec) {
          uiState.subEditing   = false;
          uiState.timerSecLeft = uiState.timerTotalSec;
          hapticClick(now);
        } else {
          exitSubPage(now);
        }
        break;

      case SUB_CALENDAR:
        if (uiState.calendar.configured && uiState.calendar.paired) {
          calendarSvc.requestRefresh();
          hapticClick(now);
        } else {
          exitSubPage(now);
        }
        break;

      case SUB_PAIRING:
        calendarSvc.clearJustPaired();
        if (pairingReturnToAgenda) {
          pairingReturnToAgenda = false;
          uiState.subPage = SUB_CALENDAR;
          uiState.subCursor = 0;
          hapticRotate(now);
        } else {
          exitSubPage(now);
        }
        break;

      case SUB_FACTORY_RESET:
        uiState.resetHoldPct = 0;
        uiState.subPage = SUB_SETTINGS;
        uiState.subCursor = 9;
        uiState.subEditing = false;
        hapticRotate(now);
        break;

      case SUB_OTA:
        uiState.otaHoldPct = 0;
        uiState.subPage = SUB_SETTINGS;
        uiState.subCursor = 8;
        uiState.subEditing = false;
        hapticRotate(now);
        break;

      default:
        // Tutte le altre sottopagine: INDIETRO rapido al Menu
        exitSubPage(now);
        break;
    }
    return;
  }

  // Schermate principali
  switch (uiState.page) {
    case PAGE_CLOCK:
      // Home: scorre rapidamente i preset dei 13 LED (pressione lunga li spegne/riaccende)
      appCfg.ledPreset = (uint8_t)((appCfg.ledPreset + 1) % LED_PRESET_COUNT);
      syncUiFromConfig();
      configMgr.save(appCfg);
      updateLeds(now);
      hapticClick(now);
      break;

    case PAGE_POMODORO:
      // Focus: reset rapido sessione Pomodoro (torna a FOCUS ciclo 1, fermo)
      resetPomodoro(now);
      hapticClick(now);
      break;

    case PAGE_CLIMATE:
      // Stanza IN: cambio rapido Tema Scuro / Chiaro
      appCfg.darkMode = !appCfg.darkMode;
      syncUiFromConfig();
      configMgr.save(appCfg);
      updateLeds(now);
      hapticClick(now);
      break;

    case PAGE_MENU:
    default:
      // Menu App: ritorno istantaneo alla Home
      goHomeDirect(now);
      break;
  }
}

void handleTouchSensor(unsigned long now) {
  if (otaSvc.isDownloading()) {
    return;
  }
  const bool touched = (digitalRead(TOUCH_PIN) == TOUCH_ACTIVE);

  if (touched && !touchPressed) {
    touchPressed         = true;
    touchLongHandled     = false;
    touchDismissedAlert  = false;
    touchAlertActive     = false;
    touchConsumedForWake = false;
    touchDownTime        = now;

    // Timer (senza sveglia attiva): qualsiasi tocco ferma immediatamente l'allarme
    if (timerRinging && !alarmRinging) {
      stopTimerAlert(now);
      wakeScreen(now);
      triggerTouchAnim(now);
      hapticClick(now);
      touchDismissedAlert = true;
      return;
    }

    // Sveglia attiva: con Snooze OFF spegne subito; con Snooze ON attende tap breve (Snooze) o hold 0.7s (Stop)
    if (alarmRinging) {
      if (appCfg.alarmSnoozeMin == 0) {
        stopAnyActiveAlert(now);
        triggerTouchAnim(now);
        hapticClick(now);
        touchDismissedAlert = true;
      } else {
        touchAlertActive = true;
        triggerTouchAnim(now);
      }
      return;
    }

    // Alba anticipata attiva prima del buzzer: tocco la interrompe subito
    if (preSunriseProgress > 0.0f) {
      dismissPreSunriseIfActive(now);
      wakeScreen(now);
      triggerTouchAnim(now);
      hapticClick(now);
      touchConsumedForWake = true;
      return;
    }

    if (isSleeping) {
      // Il tocco viene CONSUMATO esclusivamente per il risveglio (nessuna azione sottostante)
      wakeScreen(now);
      triggerTouchAnim(now);
      hapticRotate(now);
      touchConsumedForWake = true;
      return;
    }

    lastActivityMs = now;
    triggerTouchAnim(now);
  } else if (touched && touchPressed && touchAlertActive && !touchLongHandled) {
    // Sveglia con Snooze abilitato: tocco lungo 0.7s -> spegnimento definitivo
    if (now - touchDownTime >= 700UL) {
      touchLongHandled = true;
      touchAlertActive = false;
      stopAnyActiveAlert(now);
      hapticClick(now);
    }
  } else if (touched && touchPressed && !touchLongHandled &&
             !touchDismissedAlert && !touchAlertActive && !touchConsumedForWake) {
    // Tocco lungo (0.7s): da sottopagina torna subito a Home, altrimenti toggle ON/OFF 13 LED
    if (now - touchDownTime >= 700UL) {
      touchLongHandled = true;
      lastActivityMs = now;
      if (uiState.subPage != SUB_NONE) {
        goHomeDirect(now);
      } else {
        if (appCfg.ledPreset == LED_PRESET_OFF) {
          appCfg.ledPreset = (lastNonOffLedPreset != LED_PRESET_OFF)
                                 ? lastNonOffLedPreset
                                 : (uint8_t)LED_PRESET_WARM_BRAUN;
        } else {
          lastNonOffLedPreset = appCfg.ledPreset;
          appCfg.ledPreset = LED_PRESET_OFF;
        }
        syncUiFromConfig();
        configMgr.save(appCfg);
        updateLeds(now);
        hapticClick(now);
      }
    }
  } else if (!touched && touchPressed) {
    touchPressed = false;
    if (touchAlertActive && !touchLongHandled) {
      // Rilascio prima di 0.7s mentre suona la sveglia con Snooze attivo -> SNOOZE!
      touchAlertActive = false;
      if (timerRinging) stopTimerAlert(now);
      snoozeAlarm(now);
      hapticClick(now);
    } else if (!touchLongHandled && !touchDismissedAlert && !touchAlertActive &&
               !touchConsumedForWake && (now - touchDownTime >= 35UL)) {
      lastActivityMs = now;
      handleContextualTouchTap(now);
    }
    touchAlertActive     = false;
    touchConsumedForWake = false;
    touchDismissedAlert  = false;
  }
}

void handleInputs(unsigned long now) {
  // 1. Sensore Touch capacitivo superiore TTP223 (GPIO 4)
  handleTouchSensor(now);

  // 2. Consuma tutti gli scatti encoder accumulati dall'ISR Gray-code (zero perdite a 10 Hz!)
  int16_t detents = 0;
  bool swEdge = false;
  portENTER_CRITICAL(&s_encMux);
  detents = s_encDetentDelta;
  s_encDetentDelta = 0;
  swEdge = s_encSwFallEdge;
  s_encSwFallEdge = false;
  portEXIT_CRITICAL(&s_encMux);

  if (detents != 0) {
    const int stepDir = (detents > 0) ? 1 : -1;
    int16_t count = (detents > 0) ? detents : (int16_t)(-detents);
    if (count > 8) count = 8; // Limita burst estremi
    for (int16_t i = 0; i < count; i++) {
      handleRotateStep(stepDir, now);
    }
  }

  // 3. Pulsante encoder (GPIO 17, fronte agganciato via ISR + gestione hold/double-click)
  const bool swDown = (digitalRead(ENC_SW) == LOW) || (swEdge && !btnPressed);

  if (swDown && !btnPressed) {
    btnPressed         = true;
    longPressHandled   = false;
    btnConsumedForWake = false;
    btnDownTime        = now;

    if (isSleeping && !alarmRinging && !timerRinging) {
      wakeScreen(now);
      btnConsumedForWake = true;
      clickCount = 0;
    } else {
      lastActivityMs = now;
    }
  } else if (swDown && btnPressed && !longPressHandled && !btnConsumedForWake) {
    if (uiState.subPage == SUB_FACTORY_RESET) {
      const unsigned long heldMs = now - btnDownTime;
      const uint8_t pct = (heldMs >= 2500UL) ? 100U : (uint8_t)((heldMs * 100UL) / 2500UL);
      uiState.resetHoldPct = pct;
      if (heldMs >= 2500UL) {
        longPressHandled = true;
        clickCount = 0;
        hapticClick(now);
        factoryResetPending = true;
        factoryResetReqMs   = now;
        factoryResetDelayMs = 60UL;
      }
    } else if (uiState.subPage == SUB_OTA && uiState.ota.state == OTA_AVAILABLE) {
      const unsigned long heldMs = now - btnDownTime;
      const uint8_t pct = (heldMs >= 2000UL) ? 100U : (uint8_t)((heldMs * 100UL) / 2000UL);
      uiState.otaHoldPct = pct;
      if (heldMs >= 2000UL) {
        longPressHandled = true;
        clickCount = 0;
        hapticClick(now);
        startOtaInstallSafe(now);
      }
    } else if (now - btnDownTime >= 800UL) {
      longPressHandled = true;
      clickCount = 0;
      handleLongPress(now);
    }
  } else if (!swDown && btnPressed) {
    btnPressed = false;
    if (uiState.subPage == SUB_FACTORY_RESET && !longPressHandled) {
      uiState.resetHoldPct = 0;
      if (!btnConsumedForWake && (now - btnDownTime >= 25UL) && (now - btnDownTime < 600UL)) {
        // Click rapido su SUB_FACTORY_RESET annulla subito senza attendere timeout double-click
        uiState.subPage = SUB_SETTINGS;
        uiState.subCursor = 9;
        uiState.subEditing = false;
        hapticRotate(now);
      }
      clickCount = 0;
    } else if (uiState.subPage == SUB_OTA && uiState.ota.state == OTA_AVAILABLE && !longPressHandled) {
      uiState.otaHoldPct = 0;
      clickCount = 0;
    } else if (!longPressHandled && !btnConsumedForWake && (now - btnDownTime >= 25UL)) {
      clickCount++;
      lastReleaseTime = now;
      if (clickCount == 2) {
        clickCount = 0;
        handleDoubleClick(now);
      }
    }
    btnConsumedForWake = false;
  }

  if (clickCount == 1 && !btnPressed && (now - lastReleaseTime > 260UL)) {
    clickCount = 0;
    handleSingleClick(now);
  }
}

// ==========================================
// 11. SETUP & LOOP
// ==========================================
void setup() {
  Serial.begin(115200);
  delay(80);

  const esp_reset_reason_t rst = esp_reset_reason();
  Serial.println("\n==========================================");
  Serial.printf("[Boot] ESP32-S3 Sveglia Mimo | Reset reason: %d (%s)\n",
                (int)rst, resetReasonToStr(rst));
  Serial.printf("[Boot] Internal DRAM free: %lu B | PSRAM found: %s (%lu B free / %lu B total)\n",
                (unsigned long)ESP.getFreeHeap(),
                psramFound() ? "YES (OPI)" : "NO",
                (unsigned long)ESP.getFreePsram(),
                (unsigned long)ESP.getPsramSize());
  Serial.println("==========================================");

  memset(&uiState, 0, sizeof(uiState));

  configMgr.load(appCfg);
  statsLogger.begin();
  webhookSvc.begin();

  syncUiFromConfig();
  uiState.page              = PAGE_CLOCK;
  uiState.subPage           = SUB_NONE;
  uiState.alarmViewSlot     = 0;
  uiState.pomoPhase         = POMO_FOCUS;
  uiState.pomoCycleIdx      = 1;
  uiState.pomoPhaseTotalSec = (int)appCfg.pomoMinutes * 60;
  uiState.pomoSecondsLeft   = uiState.pomoPhaseTotalSec;
  uiState.timerSetMin       = 5;
  uiState.timerSetSec   = 0;
  uiState.timerTotalSec = 300;
  uiState.timerSecLeft  = 300;
  uiState.hour          = 12;
  uiState.minute        = 0;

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

  buzzer.begin(BUZZER_PIN);
  dht.begin();

  flushAllPhysicalLedsOnBoot();
  ledFx.begin(strip);

  SPI.begin(TFT_SCK, TFT_MISO, TFT_MOSI, TFT_CS);
  tft.init(240, 320);
  tft.setSPISpeed(40000000);
  tft.invertDisplay(false);
  tft.setRotation(appCfg.tftRotation);

  if (!ui.begin()) {
    Serial.println("[Boot] ERRORE: impossibile allocare framebuffer grafico!");
  } else {
    Serial.printf("[Boot] Framebuffer AACanvas (153600 B) allocato in: %s | FreeDRAM=%lu B\n",
                  ui.isCanvasInPsram() ? "OPI PSRAM" : "DRAM INTERNA",
                  (unsigned long)ESP.getFreeHeap());
  }

  // Combo fisica di emergenza al boot: ENC_SW (GPIO 17) tenuto premuto per 5 secondi continui
  if (digitalRead(ENC_SW) == LOW) {
    Serial.println("[Boot] ENC_SW premuto all'avvio: attesa hold 5s per Factory Reset...");
    const unsigned long holdStart = millis();
    unsigned long lastDraw = 0;
    bool triggered = false;
    while (digitalRead(ENC_SW) == LOW) {
      const unsigned long elapsed = millis() - holdStart;
      if (elapsed >= 5000UL) {
        triggered = true;
        break;
      }
      if (lastDraw == 0UL || (millis() - lastDraw >= 60UL)) {
        lastDraw = millis();
        const uint8_t pct = (uint8_t)((elapsed * 100UL) / 5000UL);
        const uint8_t secLeft = (uint8_t)((5000UL - elapsed + 999UL) / 1000UL);
        ui.drawBootResetHold(tft, appCfg.darkMode, pct, secLeft);
      }
      delay(15);
    }
    if (triggered) {
      performFactoryReset();
    }
    Serial.println("[Boot] ENC_SW rilasciato prima dei 5s: avvio normale.");
  }

  ui.drawSplash(tft, appCfg.darkMode, "Connessione Wi-Fi...");

  webPortal.begin(&appCfg, &configMgr, &statsLogger);
  calendarSvc.begin(appCfg.calUnpairPending);
  otaSvc.begin();

  if (connectSavedWifiAtBoot()) {
    uiState.wifiConnected = true;
    uiState.apMode = false;
    configTzTime(TZ_INFO, "pool.ntp.org", "time.nist.gov");
    webPortal.startStationMode();
    weatherSvc.begin();
  } else {
    uiState.wifiConnected = false;
    uiState.apMode = true;
    currentConnectedSsid[0] = '\0';
    webPortal.startCaptivePortal();
    ui.drawSplash(tft, appCfg.darkMode, "AP: SvegliaMimo-Setup");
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
  hapticClick(now);

  prevUiState = uiState;
  needsFullRedraw = true;

  // Arma gli interrupt dell'encoder PER ULTIMI in setup(), dopo aver inizializzato lo stato!
  const uint32_t g0 = REG_READ(GPIO_IN_REG);
  s_encPrevAb = (uint8_t)((((g0 >> ENC_CLK) & 1U) << 1) | ((g0 >> ENC_DT) & 1U));
  s_encQuarterAcc  = 0;
  s_encDetentDelta = 0;
  s_encSwFallEdge  = false;
  attachInterrupt(digitalPinToInterrupt(ENC_CLK), onEncoderQuadISR, CHANGE);
  attachInterrupt(digitalPinToInterrupt(ENC_DT),  onEncoderQuadISR, CHANGE);
  attachInterrupt(digitalPinToInterrupt(ENC_SW),  onEncoderButtonISR, FALLING);
}

void loop() {
  const unsigned long now = millis();

  // 1. Input touch + encoder ISR + animazioni touch/flip + audio/aptico non bloccante
  handleInputs(now);
  updateTouchAnim(now);
  updateFlipAnim(now);
  buzzer.update(now);

  // 2. Controllo Auto-Sleep schermo (disabilitato durante allarmi o OTA interattivo/download)
  const bool otaBlocksSleep = otaSvc.isDownloading() ||
                              (uiState.subPage == SUB_OTA && otaSvc.isBusy());
  const unsigned long scrTimeoutMs = ConfigManager::screenTimeoutMs(appCfg.screenTimeout);
  if (!isSleeping && scrTimeoutMs > 0UL && !alarmRinging && !timerRinging &&
      !otaBlocksSleep && (now - lastActivityMs >= scrTimeoutMs)) {
    enterSleep(now);
  }

  // 3. Animazione Box Breathing 4-4-4-4 (~25 FPS)
  if (uiState.subPage == SUB_BREATH && uiState.breathRunning && (now - lastBreathAnim >= 40UL)) {
    lastBreathAnim = now;
    updateBoxBreathing(now);
    updateLeds(now);
  }

  // 4. WebServer + DNS Captive Portal (non bloccante)
  const bool stRunningNow = speedtestSvc.isRunning();
  PortalLiveStatus live;
  live.wifiConnected    = uiState.wifiConnected;
  live.apMode           = uiState.apMode;
  strncpy(live.ipStr, uiState.ipStr, sizeof(live.ipStr));
  live.ipStr[sizeof(live.ipStr) - 1] = '\0';
  strncpy(live.connectedSsid, currentConnectedSsid, sizeof(live.connectedSsid));
  live.connectedSsid[sizeof(live.connectedSsid) - 1] = '\0';
  live.wifiRssi         = (uiState.wifiConnected && !uiState.apMode) ? (int8_t)WiFi.RSSI() : 0;
  live.speedtestRunning = stRunningNow;
  live.otaBusy          = otaSvc.isBusy();
  live.wifiSwitching    = (wsmState != WSM_IDLE);
  strncpy(live.wifiSwitchMsg, wsmStatusMsg, sizeof(live.wifiSwitchMsg));
  live.wifiSwitchMsg[sizeof(live.wifiSwitchMsg) - 1] = '\0';
  live.hasValidTime     = uiState.hasValidTime;
  live.currentEpoch     = uiState.currentEpoch;
  live.fullYear         = currentFullYear;
  live.month1to12      = (uint8_t)(uiState.mon + 1);
  live.mday            = uiState.mday;
  live.hour            = uiState.hour;
  live.minute          = uiState.minute;
  live.tempC           = uiState.tempC;
  live.humPct          = uiState.humPct;
  live.sensorValid     = uiState.sensorValid;
  live.pomoSecondsLeft = uiState.pomoSecondsLeft;
  live.pomoRunning     = uiState.pomoRunning;
  live.pomoPhase       = uiState.pomoPhase;
  live.pomoCycleIdx    = uiState.pomoCycleIdx;
  live.alarmRinging    = alarmRinging || timerRinging;
  live.snoozeActive    = snoozeActive;
  live.snoozeHour      = snoozeTargetHour;
  live.snoozeMinute    = snoozeTargetMin;
  live.nightActive     = uiState.nightActive;
  live.windDownActive  = uiState.windDownActive;
  live.weather         = uiState.weather;
  live.speedtest       = uiState.speedtest;
  live.calendar           = uiState.calendar;
  live.ota                = uiState.ota;
  live.otaUpdateAvailable = uiState.otaUpdateAvailable;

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
    if (uiState.pomoRunning && uiState.pomoPhase == POMO_FOCUS) {
      fireWebhookIfEnabled(appCfg.whPomoStart, "pomo_start", appCfg.pomoMinutes);
    }
  }
  if (webChanges.pomoResetRequested) {
    resetPomodoro(now);
  }
  if (webChanges.alarmStopRequested) {
    if (!stopAnyActiveAlert(now) && snoozeActive) {
      stopAlarmDefinitive(now);
    }
  }
  if (webChanges.speedtestRequested) {
    if (!speedtestSvc.isRunning() && !calendarSvc.isBusy() && !otaSvc.isBusy() &&
        wsmState == WSM_IDLE && !webPortal.isWifiScanPending()) {
      speedtestSvc.start(uiState.wifiConnected);
      updateLeds(now);
    }
  }
  if (webChanges.wifiSwitchRequested) {
    if (!speedtestSvc.isRunning() && !otaSvc.isBusy()) {
      startWifiSwitchDeferred(now);
    }
  }
  if (webChanges.breathStartRequested) {
    if (!otaSvc.isDownloading()) startBoxBreathing(now);
  }
  if (webChanges.calendarRefreshRequested) {
    calendarSvc.requestRefresh();
  }
  if (webChanges.calendarPairRequested) {
    calendarSvc.requestPairStart();
  }
  if (webChanges.otaCheckRequested) {
    otaSvc.requestCheck(uiState.wifiConnected, uiState.apMode, isOtherNetBusyForOta());
  }
  if (webChanges.otaInstallRequested) {
    startOtaInstallSafe(now);
  }
  if (webChanges.factoryResetRequested) {
    factoryResetPending = true;
    factoryResetReqMs   = now;
    factoryResetDelayMs = 600UL; // Lascia 600 ms al WebServer per inviare HTTP 200 al browser
  }

  if (factoryResetPending && (now - factoryResetReqMs >= factoryResetDelayMs)) {
    factoryResetPending = false;
    performFactoryReset();
  }

  // 5. Macchina a stati cambio rete Wi-Fi + controllo STA ogni 15s (non bloccante)
  updateWifiStateMachine(now);

  if (wsmState == WSM_IDLE && !uiState.apMode && !stRunningNow &&
      !webPortal.isWifiScanPending() && (now - lastWifiCheck >= 15000UL)) {
    lastWifiCheck = now;
    const bool connected = (WiFi.status() == WL_CONNECTED);
    uiState.wifiConnected = connected;
    if (connected) {
      updateIpString();
    } else {
      WiFi.reconnect();
    }
  }

  // 6. Meteo Open-Meteo, Google Calendar (TLS serializzato), Speedtest & OTA Remoto
  otaSvc.update(now);

  // Scheduler OTA silenzioso in background (non sveglia schermo, non tocca buzzer/LED)
  if (OtaService::isConfigured() && uiState.wifiConnected && !uiState.apMode) {
    if (!otaBgArmed) {
      otaBgArmed  = true;
      otaBgRefMs  = now;
      otaBgWaitMs = OTA_BG_FIRST_DELAY_MS;
    } else {
      bool silentFailed = false;
      if (otaSvc.consumeSilentCheckDone(silentFailed)) {
        otaBgRefMs  = now;
        otaBgWaitMs = silentFailed ? OTA_BG_RETRY_FAIL_MS : OTA_BG_PERIOD_MS;
      } else if ((now - otaBgRefMs) >= otaBgWaitMs) {
        const bool canSilentCheck = !otaSvc.isBusy() &&
                                    !isOtherNetBusyForOta() &&
                                    !alarmRinging && !timerRinging &&
                                    !uiState.swRunning && !uiState.nightActive;
        if (canSilentCheck && otaSvc.requestCheck(true, false, false, true)) {
          otaBgRefMs  = now;
          otaBgWaitMs = OTA_BG_DEFER_BUSY_MS; // Verrà sovrascritto a 12h o 1h al termine del task
        } else {
          otaBgRefMs  = now;
          otaBgWaitMs = OTA_BG_DEFER_BUSY_MS; // Riprova tra 2 minuti
        }
      }
    }
  } else {
    otaBgArmed = false;
  }

  const bool stRunning = speedtestSvc.isRunning();
  const bool otaBusy   = otaSvc.isBusy();
  const bool wifiBusy  = (wsmState != WSM_IDLE) || webPortal.isWifiScanPending();
  const bool calBusy   = calendarSvc.isBusy();
  weatherSvc.update(now, uiState.wifiConnected, stRunning || calBusy || wifiBusy || otaBusy,
                    appCfg.weatherLat, appCfg.weatherLon);
  const bool wthBusy   = weatherSvc.isBusy();
  calendarSvc.update(now, uiState.wifiConnected, uiState.apMode, uiState.hasValidTime,
                     stRunning || wthBusy || wifiBusy || otaBusy, uiState.subPage == SUB_PAIRING);

  if (calendarSvc.consumeUnpairPendingCleared()) {
    appCfg.calUnpairPending = false;
    configMgr.setCalUnpairPending(false);
    Serial.println("[Calendar] Flag calUnpairPending azzerato in NVS");
  }

  uiState.weather            = weatherSvc.getData();
  uiState.speedtest          = speedtestSvc.getData();
  uiState.calendar           = calendarSvc.getData();
  uiState.ota                = otaSvc.getData();
  uiState.otaUpdateAvailable = otaSvc.hasUpdateAvailable();
  strncpy(uiState.otaLatestVersion, uiState.ota.latestVersion, sizeof(uiState.otaLatestVersion) - 1);
  uiState.otaLatestVersion[sizeof(uiState.otaLatestVersion) - 1] = '\0';

  // Scadenza animazione promemoria Calendar 10m
  if (calReminderAnimActive && (now - calReminderAnimStartMs >= CAL_REMINDER_ANIM_DUR_MS)) {
    calReminderAnimActive = false;
    updateLeds(now);
  }

  // 7. Luminosità schermo & 13 LED WS2812B (~45 FPS sui preset dinamici)
  const bool ledAnimated = ConfigManager::isAnimatedLedPreset(appCfg.ledPreset) ||
                           alarmRinging || timerRinging || calReminderAnimActive;
  const bool breathDrivingLeds = (uiState.subPage == SUB_BREATH && uiState.breathRunning);

  if (now - lastLdrRead >= 400UL) {
    lastLdrRead = now;
    updateBacklight();
    if ((!ledAnimated && !breathDrivingLeds) || (isSleeping && preSunriseProgress > 0.0f)) {
      updateLeds(now);
    }
  }
  if (!isSleeping && ledAnimated && !breathDrivingLeds && (now - lastLedAnim >= 22UL)) {
    lastLedAnim = now;
    updateLeds(now);
  }

  // 8. Sensore DHT22 (sospeso durante Cronometro 10 Hz o flash OTA)
  const bool swOnScreenActive = (uiState.subPage == SUB_STOPWATCH && uiState.swRunning);
  const unsigned long dhtInterval = (uiState.subPage == SUB_NONE && uiState.page == PAGE_CLIMATE)
                                        ? 3000UL
                                        : 10000UL;
  if (!swOnScreenActive && !otaSvc.isDownloading() && (now - lastDhtRead >= dhtInterval)) {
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

  // 10. Tick Pomodoro a cicli automatici (background)
  if (uiState.pomoRunning && (now - lastPomoTick >= 1000UL)) {
    lastPomoTick += 1000UL;
    if (now - lastPomoTick >= 3000UL) {
      lastPomoTick = now;
    }
    if (uiState.pomoSecondsLeft > 0) {
      uiState.pomoSecondsLeft--;
    } else if (!appCfg.pomoCycles) {
      // Modalità singola fase (cicli disattivi)
      uiState.pomoRunning = false;
      wakeScreen(now);
      beepPomoDone(now);
      statsLogger.recordPomodoro(uiState.hasValidTime, currentFullYear,
                                 (uint8_t)(uiState.mon + 1), uiState.mday, appCfg.pomoMinutes);
      fireWebhookIfEnabled(appCfg.whPomoEnd, "pomo_end", appCfg.pomoMinutes);
      uiState.pomoPhase         = POMO_FOCUS;
      uiState.pomoCycleIdx      = 1;
      uiState.pomoPhaseTotalSec = (int)appCfg.pomoMinutes * 60;
      uiState.pomoSecondsLeft   = uiState.pomoPhaseTotalSec;
      updateLeds(now);
    } else if (uiState.pomoPhase == POMO_FOCUS) {
      // Fine sessione Focus: salva in StatsLogger, webhook, 3 toni -> avvia Pausa automatica
      wakeScreen(now);
      beepPomoDone(now);
      statsLogger.recordPomodoro(uiState.hasValidTime, currentFullYear,
                                 (uint8_t)(uiState.mon + 1), uiState.mday, appCfg.pomoMinutes);
      fireWebhookIfEnabled(appCfg.whPomoEnd, "pomo_end", appCfg.pomoMinutes);
      if (uiState.pomoCycleIdx >= appCfg.pomoLongEvery) {
        uiState.pomoPhase         = POMO_LONG_BREAK;
        uiState.pomoPhaseTotalSec = (int)appCfg.pomoLongBreak * 60;
      } else {
        uiState.pomoPhase         = POMO_SHORT_BREAK;
        uiState.pomoPhaseTotalSec = (int)appCfg.pomoShortBreak * 60;
      }
      uiState.pomoSecondsLeft = uiState.pomoPhaseTotalSec;
      uiState.pomoRunning     = true;
      lastPomoTick            = now;
      updateLeds(now);
    } else {
      // Fine Pausa breve/lunga: tick discreto -> torna automaticamente a Focus (ciclo successivo)
      wakeScreen(now);
      hapticClick(now);
      if (uiState.pomoPhase == POMO_LONG_BREAK || uiState.pomoCycleIdx >= appCfg.pomoLongEvery) {
        uiState.pomoCycleIdx = 1;
      } else {
        uiState.pomoCycleIdx++;
      }
      uiState.pomoPhase         = POMO_FOCUS;
      uiState.pomoPhaseTotalSec = (int)appCfg.pomoMinutes * 60;
      uiState.pomoSecondsLeft   = uiState.pomoPhaseTotalSec;
      uiState.pomoRunning       = true;
      lastPomoTick              = now;
      updateLeds(now);
      fireWebhookIfEnabled(appCfg.whPomoStart, "pomo_start", appCfg.pomoMinutes);
    }
  }

  // 11. Tick Timer conto alla rovescia (background)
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

  // 13. Rendering grafico (saltato durante Auto-Sleep)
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
