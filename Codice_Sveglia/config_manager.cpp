#include "config_manager.h"

#include <ArduinoJson.h>
#include <Preferences.h>
#include <math.h>
#include <string.h>

// Namespace NVS <= 15 caratteri (limite ESP-IDF NVS)
static const char* const NVS_NS = "deskclock_v1";

static void parseSemVerTriplet(const char* s, uint32_t& maj, uint32_t& min, uint32_t& pat) {
  maj = 0; min = 0; pat = 0;
  if (!s) return;
  while (*s == ' ' || *s == 'v' || *s == 'V') s++;
  uint32_t parts[3] = {0, 0, 0};
  for (int i = 0; i < 3 && *s != '\0'; ++i) {
    while (*s >= '0' && *s <= '9') {
      parts[i] = parts[i] * 10UL + (uint32_t)(*s - '0');
      s++;
    }
    if (*s == '.') s++;
    else break;
  }
  maj = parts[0];
  min = parts[1];
  pat = parts[2];
}

int compareSemVer(const char* a, const char* b) {
  uint32_t aMaj, aMin, aPat, bMaj, bMin, bPat;
  parseSemVerTriplet(a, aMaj, aMin, aPat);
  parseSemVerTriplet(b, bMaj, bMin, bPat);
  if (aMaj != bMaj) return (aMaj > bMaj) ? 1 : -1;
  if (aMin != bMin) return (aMin > bMin) ? 1 : -1;
  if (aPat != bPat) return (aPat > bPat) ? 1 : -1;
  return 0;
}

// Credenziali Wi-Fi predefinite al primissimo avvio: vuote per avviare subito il Captive Portal SvegliaMimo-Setup
static const char* const DEFAULT_WIFI_SSID = "";
static const char* const DEFAULT_WIFI_PASS = "";

void ConfigManager::setDefaults(AppConfig& cfg) {
  memset(&cfg, 0, sizeof(cfg));

  if (DEFAULT_WIFI_SSID[0] != '\0') {
    strncpy(cfg.wifiNets[0].ssid, DEFAULT_WIFI_SSID, sizeof(cfg.wifiNets[0].ssid) - 1);
    strncpy(cfg.wifiNets[0].pass, DEFAULT_WIFI_PASS, sizeof(cfg.wifiNets[0].pass) - 1);
    cfg.wifiNetCount  = 1;
    cfg.wifiActiveIdx = 0;
  } else {
    cfg.wifiNetCount  = 0;
    cfg.wifiActiveIdx = 0;
  }
  syncActiveWifiFields(cfg);

  cfg.darkMode         = false;
  cfg.watchface        = WF_BRAUN;
  cfg.buzzerEnabled    = true;
  cfg.buzzerTone       = BUZZ_TONE_CLASSIC;
  cfg.screenTimeout    = SCR_TO_1M;
  cfg.autoBrightness   = true;
  cfg.manualBrightness = 190;
  cfg.tftRotation      = 1;

  cfg.ledPreset        = LED_PRESET_WARM_BRAUN;
  cfg.ledBrightness    = 70;
  cfg.ledCustomR       = 255;
  cfg.ledCustomG       = 175;
  cfg.ledCustomB       = 80;

  cfg.nightModeEnabled = false;
  cfg.nightStartHour   = 23;
  cfg.nightEndHour     = 7;
  cfg.windDownEnabled  = true;

  cfg.pomoMinutes      = 25;
  cfg.pomoCycles       = true;
  cfg.pomoShortBreak   = 5;
  cfg.pomoLongBreak    = 15;
  cfg.pomoLongEvery    = 4;

  cfg.alarms[0]        = {false, 7, 30, ALARM_DAYS_ALL};
  cfg.alarms[1]        = {false, 8,  0, ALARM_DAYS_WEEKDAY};
  cfg.alarms[2]        = {false, 9,  0, ALARM_DAYS_WEEKEND};
  cfg.alarmSnoozeMin   = 9;
  cfg.alarmSunriseMin  = 10;

  // Coordinate default: Castelfranco Veneto
  cfg.weatherLat       = 45.6710f;
  cfg.weatherLon       = 11.9277f;
  strncpy(cfg.weatherCity, "Castelfranco V.", sizeof(cfg.weatherCity) - 1);

  cfg.webhookUrl[0]    = '\0';
  cfg.whPomoStart      = false;
  cfg.whPomoEnd        = true;
  cfg.whAlarmStart     = false;

  cfg.calReminder10m   = true;
  cfg.calUnpairPending = false;
}

void ConfigManager::load(AppConfig& cfg) {
  setDefaults(cfg);

  Preferences prefs;
  if (!prefs.begin(NVS_NS, true)) {
    return;
  }

  if (prefs.isKey("wcnt")) {
    const uint8_t rawCnt = prefs.getUChar("wcnt", 0);
    const uint8_t clampedCnt = (rawCnt <= WIFI_MAX_NETWORKS) ? rawCnt : WIFI_MAX_NETWORKS;
    const uint8_t rawAct = prefs.getUChar("wact", 0);

    memset(cfg.wifiNets, 0, sizeof(cfg.wifiNets));
    cfg.wifiNetCount = 0;
    cfg.wifiActiveIdx = 0;

    char ks[6];
    char kp[6];
    for (uint8_t i = 0; i < clampedCnt; ++i) {
      snprintf(ks, sizeof(ks), "ws%u", (unsigned)i);
      snprintf(kp, sizeof(kp), "wp%u", (unsigned)i);
      char sBuf[33] = {0};
      char pBuf[65] = {0};
      if (prefs.isKey(ks)) prefs.getString(ks, sBuf, sizeof(sBuf));
      if (prefs.isKey(kp)) prefs.getString(kp, pBuf, sizeof(pBuf));
      if (sBuf[0] != '\0') {
        const uint8_t dst = cfg.wifiNetCount;
        strncpy(cfg.wifiNets[dst].ssid, sBuf, sizeof(cfg.wifiNets[dst].ssid) - 1);
        strncpy(cfg.wifiNets[dst].pass, pBuf, sizeof(cfg.wifiNets[dst].pass) - 1);
        if (i == rawAct) {
          cfg.wifiActiveIdx = dst;
        }
        cfg.wifiNetCount++;
      }
    }
    if (cfg.wifiNetCount > 0 && cfg.wifiActiveIdx >= cfg.wifiNetCount) {
      cfg.wifiActiveIdx = 0;
    }
    syncActiveWifiFields(cfg);
  } else {
    // Migrazione retrocompatibile da singola rete ("ssid"/"pass")
    if (prefs.isKey("ssid")) {
      prefs.getString("ssid", cfg.wifiSsid, sizeof(cfg.wifiSsid));
    }
    if (prefs.isKey("pass")) {
      prefs.getString("pass", cfg.wifiPass, sizeof(cfg.wifiPass));
    }
    memset(cfg.wifiNets, 0, sizeof(cfg.wifiNets));
    if (cfg.wifiSsid[0] != '\0') {
      strncpy(cfg.wifiNets[0].ssid, cfg.wifiSsid, sizeof(cfg.wifiNets[0].ssid) - 1);
      strncpy(cfg.wifiNets[0].pass, cfg.wifiPass, sizeof(cfg.wifiNets[0].pass) - 1);
      cfg.wifiNetCount = 1;
      cfg.wifiActiveIdx = 0;
    } else {
      cfg.wifiNetCount = 0;
      cfg.wifiActiveIdx = 0;
    }
  }

  cfg.darkMode         = prefs.getBool("dark", cfg.darkMode);
  cfg.watchface        = prefs.getUChar("wface", cfg.watchface);
  if (cfg.watchface >= WF_COUNT) cfg.watchface = WF_BRAUN;
  cfg.buzzerEnabled    = prefs.getBool("buzz", cfg.buzzerEnabled);
  cfg.buzzerTone       = prefs.getUChar("bztone", cfg.buzzerTone);
  if (cfg.buzzerTone >= BUZZ_TONE_COUNT) cfg.buzzerTone = BUZZ_TONE_CLASSIC;
  cfg.screenTimeout    = prefs.getUChar("scrto", cfg.screenTimeout);
  if (cfg.screenTimeout >= SCR_TO_COUNT) cfg.screenTimeout = SCR_TO_1M;
  cfg.autoBrightness   = prefs.getBool("autol", cfg.autoBrightness);
  cfg.manualBrightness = prefs.getUChar("manb", cfg.manualBrightness);
  cfg.tftRotation      = prefs.getUChar("rot", cfg.tftRotation);
  if (cfg.tftRotation != 1 && cfg.tftRotation != 3) cfg.tftRotation = 1;

  cfg.ledPreset        = prefs.getUChar("lpre", cfg.ledPreset);
  if (cfg.ledPreset >= LED_PRESET_COUNT) cfg.ledPreset = LED_PRESET_WARM_BRAUN;
  cfg.ledBrightness    = prefs.getUChar("lbri", cfg.ledBrightness);
  if (cfg.ledBrightness < 5) cfg.ledBrightness = 5;
  if (cfg.ledBrightness > LED_MAX_SAFE_BRIGHTNESS) cfg.ledBrightness = LED_MAX_SAFE_BRIGHTNESS;
  cfg.ledCustomR       = prefs.getUChar("ledr", cfg.ledCustomR);
  cfg.ledCustomG       = prefs.getUChar("ledg", cfg.ledCustomG);
  cfg.ledCustomB       = prefs.getUChar("ledb", cfg.ledCustomB);

  cfg.nightModeEnabled = prefs.getBool("nmod", cfg.nightModeEnabled);
  cfg.nightStartHour   = prefs.getUChar("nsta", cfg.nightStartHour) % 24;
  cfg.nightEndHour     = prefs.getUChar("nend", cfg.nightEndHour) % 24;
  cfg.windDownEnabled  = prefs.getBool("wdwn", cfg.windDownEnabled);

  cfg.pomoMinutes      = prefs.getUChar("pomo", cfg.pomoMinutes);
  if (cfg.pomoMinutes < 5 || cfg.pomoMinutes > 60) cfg.pomoMinutes = 25;
  cfg.pomoCycles       = prefs.getBool("pcyc", cfg.pomoCycles);
  cfg.pomoShortBreak   = prefs.getUChar("pbrk", cfg.pomoShortBreak);
  if (cfg.pomoShortBreak < 1 || cfg.pomoShortBreak > 15) cfg.pomoShortBreak = 5;
  cfg.pomoLongBreak    = prefs.getUChar("plng", cfg.pomoLongBreak);
  if (cfg.pomoLongBreak < 5 || cfg.pomoLongBreak > 45) cfg.pomoLongBreak = 15;
  cfg.pomoLongEvery    = prefs.getUChar("pcnt", cfg.pomoLongEvery);
  if (cfg.pomoLongEvery < 2 || cfg.pomoLongEvery > 8) cfg.pomoLongEvery = 4;

  if (prefs.isKey("al0e")) {
    char ke[6], kh[6], km[6], kd[6];
    for (uint8_t i = 0; i < ALARM_SLOT_COUNT; ++i) {
      snprintf(ke, sizeof(ke), "al%ue", (unsigned)i);
      snprintf(kh, sizeof(kh), "al%uh", (unsigned)i);
      snprintf(km, sizeof(km), "al%um", (unsigned)i);
      snprintf(kd, sizeof(kd), "al%ud", (unsigned)i);
      cfg.alarms[i].enabled  = prefs.getBool(ke, cfg.alarms[i].enabled);
      cfg.alarms[i].hour     = prefs.getUChar(kh, cfg.alarms[i].hour) % 24;
      cfg.alarms[i].minute   = prefs.getUChar(km, cfg.alarms[i].minute) % 60;
      cfg.alarms[i].daysMask = (uint8_t)(prefs.getUChar(kd, cfg.alarms[i].daysMask) & 0x7FU);
    }
  } else if (prefs.isKey("alrm") || prefs.isKey("alrh") || prefs.isKey("alrmn")) {
    // Migrazione retrocompatibile dalla singola sveglia (alrm/alrh/alrmn) allo slot 0
    cfg.alarms[0].enabled  = prefs.getBool("alrm", false);
    cfg.alarms[0].hour     = prefs.getUChar("alrh", 7) % 24;
    cfg.alarms[0].minute   = prefs.getUChar("alrmn", 30) % 60;
    cfg.alarms[0].daysMask = ALARM_DAYS_ALL;
  }
  cfg.alarmSnoozeMin  = sanitizeSnoozeMin((int)prefs.getUChar("alrsnz", cfg.alarmSnoozeMin));
  cfg.alarmSunriseMin = sanitizeSunriseMin((int)prefs.getUChar("alrsun", cfg.alarmSunriseMin));

  cfg.weatherLat       = prefs.getFloat("wlat", cfg.weatherLat);
  cfg.weatherLon       = prefs.getFloat("wlon", cfg.weatherLon);
  if (prefs.isKey("wcity")) {
    prefs.getString("wcity", cfg.weatherCity, sizeof(cfg.weatherCity));
  }

  if (prefs.isKey("whurl")) {
    prefs.getString("whurl", cfg.webhookUrl, sizeof(cfg.webhookUrl));
  }
  cfg.whPomoStart      = prefs.getBool("whps", cfg.whPomoStart);
  cfg.whPomoEnd        = prefs.getBool("whpe", cfg.whPomoEnd);
  cfg.whAlarmStart     = prefs.getBool("whal", cfg.whAlarmStart);
  cfg.calReminder10m   = prefs.getBool("calrem", cfg.calReminder10m);
  cfg.calUnpairPending = prefs.getBool("calunp", false);

  prefs.end();
}

static void putBoolIfChanged(Preferences& p, const char* key, bool val) {
  if (!p.isKey(key) || p.getBool(key, !val) != val) {
    p.putBool(key, val);
  }
}

static void putUCharIfChanged(Preferences& p, const char* key, uint8_t val) {
  if (!p.isKey(key) || p.getUChar(key, (uint8_t)(val ^ 0xFF)) != val) {
    p.putUChar(key, val);
  }
}

static void putFloatIfChanged(Preferences& p, const char* key, float val) {
  if (!p.isKey(key) || fabsf(p.getFloat(key, 0.0f) - val) > 0.00005f) {
    p.putFloat(key, val);
  }
}

static void putStringIfChanged(Preferences& p, const char* key, const char* val) {
  char cur[130];
  cur[0] = '\0';
  if (!p.isKey(key)) {
    p.putString(key, val);
    return;
  }
  p.getString(key, cur, sizeof(cur));
  if (strcmp(cur, val) != 0) {
    p.putString(key, val);
  }
}

bool ConfigManager::save(const AppConfig& cfg) {
  Preferences prefs;
  if (!prefs.begin(NVS_NS, false)) {
    return false;
  }

  putStringIfChanged(prefs, "ssid", cfg.wifiSsid);
  putStringIfChanged(prefs, "pass", cfg.wifiPass);

  const uint8_t safeCnt = (cfg.wifiNetCount <= WIFI_MAX_NETWORKS) ? cfg.wifiNetCount : WIFI_MAX_NETWORKS;
  const uint8_t safeAct = (safeCnt > 0 && cfg.wifiActiveIdx < safeCnt) ? cfg.wifiActiveIdx : 0;
  putUCharIfChanged(prefs, "wcnt", safeCnt);
  putUCharIfChanged(prefs, "wact", safeAct);

  char ks[6];
  char kp[6];
  for (uint8_t i = 0; i < WIFI_MAX_NETWORKS; ++i) {
    snprintf(ks, sizeof(ks), "ws%u", (unsigned)i);
    snprintf(kp, sizeof(kp), "wp%u", (unsigned)i);
    if (i < safeCnt) {
      putStringIfChanged(prefs, ks, cfg.wifiNets[i].ssid);
      putStringIfChanged(prefs, kp, cfg.wifiNets[i].pass);
    } else {
      putStringIfChanged(prefs, ks, "");
      putStringIfChanged(prefs, kp, "");
    }
  }

  putBoolIfChanged(prefs, "dark", cfg.darkMode);
  putUCharIfChanged(prefs, "wface", (cfg.watchface < WF_COUNT) ? cfg.watchface : (uint8_t)WF_BRAUN);
  putBoolIfChanged(prefs, "buzz", cfg.buzzerEnabled);
  putUCharIfChanged(prefs, "bztone", cfg.buzzerTone);
  putUCharIfChanged(prefs, "scrto", cfg.screenTimeout);
  putBoolIfChanged(prefs, "autol", cfg.autoBrightness);
  putUCharIfChanged(prefs, "manb", cfg.manualBrightness);
  putUCharIfChanged(prefs, "rot", cfg.tftRotation);

  putUCharIfChanged(prefs, "lpre", cfg.ledPreset);
  putUCharIfChanged(prefs, "lbri", cfg.ledBrightness);
  putUCharIfChanged(prefs, "ledr", cfg.ledCustomR);
  putUCharIfChanged(prefs, "ledg", cfg.ledCustomG);
  putUCharIfChanged(prefs, "ledb", cfg.ledCustomB);

  putBoolIfChanged(prefs, "nmod", cfg.nightModeEnabled);
  putUCharIfChanged(prefs, "nsta", cfg.nightStartHour);
  putUCharIfChanged(prefs, "nend", cfg.nightEndHour);
  putBoolIfChanged(prefs, "wdwn", cfg.windDownEnabled);

  putUCharIfChanged(prefs, "pomo", cfg.pomoMinutes);
  putBoolIfChanged(prefs, "pcyc", cfg.pomoCycles);
  putUCharIfChanged(prefs, "pbrk", cfg.pomoShortBreak);
  putUCharIfChanged(prefs, "plng", cfg.pomoLongBreak);
  putUCharIfChanged(prefs, "pcnt", cfg.pomoLongEvery);

  char ke[6], kh[6], km[6], kd[6];
  for (uint8_t i = 0; i < ALARM_SLOT_COUNT; ++i) {
    snprintf(ke, sizeof(ke), "al%ue", (unsigned)i);
    snprintf(kh, sizeof(kh), "al%uh", (unsigned)i);
    snprintf(km, sizeof(km), "al%um", (unsigned)i);
    snprintf(kd, sizeof(kd), "al%ud", (unsigned)i);
    putBoolIfChanged(prefs, ke, cfg.alarms[i].enabled);
    putUCharIfChanged(prefs, kh, cfg.alarms[i].hour % 24);
    putUCharIfChanged(prefs, km, cfg.alarms[i].minute % 60);
    putUCharIfChanged(prefs, kd, (uint8_t)(cfg.alarms[i].daysMask & 0x7FU));
  }
  putUCharIfChanged(prefs, "alrsnz", sanitizeSnoozeMin(cfg.alarmSnoozeMin));
  putUCharIfChanged(prefs, "alrsun", sanitizeSunriseMin(cfg.alarmSunriseMin));

  putFloatIfChanged(prefs, "wlat", cfg.weatherLat);
  putFloatIfChanged(prefs, "wlon", cfg.weatherLon);
  putStringIfChanged(prefs, "wcity", cfg.weatherCity);

  putStringIfChanged(prefs, "whurl", cfg.webhookUrl);
  putBoolIfChanged(prefs, "whps", cfg.whPomoStart);
  putBoolIfChanged(prefs, "whpe", cfg.whPomoEnd);
  putBoolIfChanged(prefs, "whal", cfg.whAlarmStart);
  putBoolIfChanged(prefs, "calrem", cfg.calReminder10m);
  putBoolIfChanged(prefs, "calunp", cfg.calUnpairPending);

  prefs.end();
  return true;
}

bool ConfigManager::factoryResetNvs(bool setCalUnpairPending) {
  Preferences prefs;
  if (!prefs.begin(NVS_NS, false)) {
    return false;
  }
  const bool cleared = prefs.clear();
  // Imposta esplicitamente 0 reti salvate così al riavvio non carica SSID predefiniti
  // e apre automaticamente il Captive Portal / AP "SvegliaMimo-Setup"
  prefs.putUChar("wcnt", 0);
  if (setCalUnpairPending) {
    prefs.putBool("calunp", true);
  }
  prefs.end();
  return cleared;
}

bool ConfigManager::setCalUnpairPending(bool pending) {
  Preferences prefs;
  if (!prefs.begin(NVS_NS, false)) {
    return false;
  }
  putBoolIfChanged(prefs, "calunp", pending);
  prefs.end();
  return true;
}

bool ConfigManager::isInNightWindow(const AppConfig& cfg, uint8_t currentHour) {
  if (!cfg.nightModeEnabled) return false;
  if (cfg.nightStartHour == cfg.nightEndHour) return false;
  if (cfg.nightStartHour < cfg.nightEndHour) {
    return (currentHour >= cfg.nightStartHour && currentHour < cfg.nightEndHour);
  }
  return (currentHour >= cfg.nightStartHour || currentHour < cfg.nightEndHour);
}

unsigned long ConfigManager::screenTimeoutMs(uint8_t mode) {
  switch (mode) {
    case SCR_TO_30S:   return 30000UL;
    case SCR_TO_1M:    return 60000UL;
    case SCR_TO_2M:    return 120000UL;
    case SCR_TO_5M:    return 300000UL;
    case SCR_TO_10M:   return 600000UL;
    case SCR_TO_NEVER:
    default:           return 0UL;
  }
}

bool ConfigManager::isAnimatedLedPreset(uint8_t preset) {
  return (preset == LED_PRESET_RAINBOW ||
          preset == LED_PRESET_BREATHING ||
          preset == LED_PRESET_COMET ||
          preset == LED_PRESET_FIRE ||
          preset == LED_PRESET_AURORA ||
          preset == LED_PRESET_SUNSET ||
          preset == LED_PRESET_TWINKLE ||
          preset == LED_PRESET_COLOR_WIPE);
}

float ConfigManager::calcWindDownProgress(const AppConfig& cfg, bool hasValidTime,
                                          uint8_t hour, uint8_t minute, uint8_t second) {
  if (!hasValidTime || !cfg.nightModeEnabled || !cfg.windDownEnabled) return 0.0f;
  if (cfg.nightStartHour == cfg.nightEndHour) return 0.0f;
  if (isInNightWindow(cfg, hour)) return 0.0f;

  const int32_t nowSec   = (int32_t)hour * 3600 + (int32_t)minute * 60 + (int32_t)second;
  const int32_t startSec = (int32_t)cfg.nightStartHour * 3600;
  int32_t secUntil = startSec - nowSec;
  if (secUntil < 0) secUntil += 86400;

  if (secUntil <= 0 || secUntil > 1800) return 0.0f; // Finestra 30 min = 1800 s
  float prog = 1.0f - ((float)secUntil / 1800.0f);
  if (prog < 0.0f) prog = 0.0f;
  if (prog > 1.0f) prog = 1.0f;
  return prog;
}

uint8_t ConfigManager::sanitizeSnoozeMin(int val) {
  if (val <= 0)  return 0;
  if (val <= 5)  return 5;
  if (val <= 9)  return 9;
  if (val <= 10) return 10;
  return 15;
}

uint8_t ConfigManager::sanitizeSunriseMin(int val) {
  if (val <= 0)  return 0;
  if (val <= 5)  return 5;
  if (val <= 10) return 10;
  return 15;
}

uint8_t ConfigManager::stepSnoozeMin(uint8_t current, int dir) {
  static const uint8_t VALS[5] = {0, 5, 9, 10, 15};
  int idx = 2; // default 9
  for (int i = 0; i < 5; ++i) {
    if (VALS[i] == current) { idx = i; break; }
  }
  idx = (idx + dir + 5) % 5;
  return VALS[idx];
}

uint8_t ConfigManager::stepSunriseMin(uint8_t current, int dir) {
  static const uint8_t VALS[4] = {0, 5, 10, 15};
  int idx = 2; // default 10
  for (int i = 0; i < 4; ++i) {
    if (VALS[i] == current) { idx = i; break; }
  }
  idx = (idx + dir + 4) % 4;
  return VALS[idx];
}

uint8_t ConfigManager::stepAlarmDaysPreset(uint8_t currentMask, int dir) {
  static const uint8_t PRESETS[4] = {
    ALARM_DAYS_ALL,
    ALARM_DAYS_WEEKDAY,
    ALARM_DAYS_WEEKEND,
    ALARM_DAYS_ONCE
  };
  int idx = -1;
  for (int i = 0; i < 4; ++i) {
    if ((currentMask & 0x7FU) == PRESETS[i]) { idx = i; break; }
  }
  if (idx < 0) return (dir >= 0) ? PRESETS[0] : PRESETS[3];
  idx = (idx + dir + 4) % 4;
  return PRESETS[idx];
}

const char* ConfigManager::alarmDaysLabel(uint8_t mask) {
  const uint8_t m = (uint8_t)(mask & 0x7FU);
  if (m == ALARM_DAYS_ALL)     return "TUTTI";
  if (m == ALARM_DAYS_WEEKDAY) return "LUN-VEN";
  if (m == ALARM_DAYS_WEEKEND) return "WEEKEND";
  if (m == ALARM_DAYS_ONCE)    return "1 VOLTA";
  return "CUSTOM";
}

NextAlarmInfo ConfigManager::findNextAlarm(const AppConfig& cfg, bool hasValidTime,
                                           uint8_t curWday, uint8_t curHour,
                                           uint8_t curMin, uint8_t curSec) {
  NextAlarmInfo best;
  best.found = false;
  best.slotIdx = 0;
  best.hour = 0;
  best.minute = 0;
  best.secondsUntil = 0xFFFFFFFFUL;

  if (!hasValidTime) {
    for (uint8_t i = 0; i < ALARM_SLOT_COUNT; ++i) {
      if (cfg.alarms[i].enabled) {
        best.found   = true;
        best.slotIdx = i;
        best.hour    = cfg.alarms[i].hour % 24;
        best.minute  = cfg.alarms[i].minute % 60;
        return best;
      }
    }
    return best;
  }

  const int32_t nowSecOfDay = (int32_t)(curHour % 24U) * 3600L +
                              (int32_t)(curMin % 60U) * 60L +
                              (int32_t)(curSec % 60U);

  for (uint8_t i = 0; i < ALARM_SLOT_COUNT; ++i) {
    const AlarmSlot& s = cfg.alarms[i];
    if (!s.enabled) continue;

    const int32_t alrSecOfDay = (int32_t)(s.hour % 24U) * 3600L +
                                (int32_t)(s.minute % 60U) * 60L;
    const uint8_t mask = (uint8_t)(s.daysMask & 0x7FU);

    uint32_t candSec = 0xFFFFFFFFUL;
    if (mask == ALARM_DAYS_ONCE) {
      int32_t dt = alrSecOfDay - nowSecOfDay;
      if (dt < 0) dt += 86400L;
      candSec = (uint32_t)dt;
    } else {
      for (int32_t dayOff = 0; dayOff <= 7; ++dayOff) {
        const uint8_t w = (uint8_t)((curWday + dayOff) % 7);
        if ((mask & (1U << w)) == 0U) continue;
        const int32_t dt = dayOff * 86400L + alrSecOfDay - nowSecOfDay;
        if (dt >= 0) {
          candSec = (uint32_t)dt;
          break;
        }
      }
    }

    if (candSec < best.secondsUntil) {
      best.found        = true;
      best.slotIdx      = i;
      best.hour         = s.hour % 24;
      best.minute       = s.minute % 60;
      best.secondsUntil = candSec;
    }
  }
  return best;
}

bool ConfigManager::isValidWifiSsid(const char* ssid) {
  if (!ssid) return false;
  const size_t len = strlen(ssid);
  return (len >= 1U && len <= 32U);
}

bool ConfigManager::isValidWifiPass(const char* pass) {
  if (!pass) return true; // Rete aperta
  const size_t len = strlen(pass);
  return (len == 0U || (len >= 8U && len <= 63U));
}

void ConfigManager::syncActiveWifiFields(AppConfig& cfg) {
  if (cfg.wifiNetCount == 0) {
    cfg.wifiActiveIdx = 0;
    cfg.wifiSsid[0] = '\0';
    cfg.wifiPass[0] = '\0';
    return;
  }
  if (cfg.wifiActiveIdx >= cfg.wifiNetCount) {
    cfg.wifiActiveIdx = 0;
  }
  strncpy(cfg.wifiSsid, cfg.wifiNets[cfg.wifiActiveIdx].ssid, sizeof(cfg.wifiSsid) - 1);
  cfg.wifiSsid[sizeof(cfg.wifiSsid) - 1] = '\0';
  strncpy(cfg.wifiPass, cfg.wifiNets[cfg.wifiActiveIdx].pass, sizeof(cfg.wifiPass) - 1);
  cfg.wifiPass[sizeof(cfg.wifiPass) - 1] = '\0';
}

int ConfigManager::findWifiNetwork(const AppConfig& cfg, const char* ssid) {
  if (!ssid || ssid[0] == '\0') return -1;
  const uint8_t cnt = (cfg.wifiNetCount <= WIFI_MAX_NETWORKS) ? cfg.wifiNetCount : WIFI_MAX_NETWORKS;
  for (uint8_t i = 0; i < cnt; ++i) {
    if (strcmp(cfg.wifiNets[i].ssid, ssid) == 0) {
      return (int)i;
    }
  }
  return -1;
}

bool ConfigManager::upsertWifiNetwork(AppConfig& cfg, const char* ssid, const char* pass,
                                      bool keepExistingPassIfEmpty) {
  if (!isValidWifiSsid(ssid)) return false;
  const char* safePass = pass ? pass : "";

  const int existingIdx = findWifiNetwork(cfg, ssid);
  WifiNetworkEntry entry;
  memset(&entry, 0, sizeof(entry));
  strncpy(entry.ssid, ssid, sizeof(entry.ssid) - 1);

  if (existingIdx >= 0) {
    if (keepExistingPassIfEmpty && safePass[0] == '\0') {
      strncpy(entry.pass, cfg.wifiNets[existingIdx].pass, sizeof(entry.pass) - 1);
    } else {
      if (!isValidWifiPass(safePass)) return false;
      strncpy(entry.pass, safePass, sizeof(entry.pass) - 1);
    }
    // Promuovi in posizione 0 (rete preferita / più recente)
    for (int i = existingIdx; i > 0; --i) {
      cfg.wifiNets[i] = cfg.wifiNets[i - 1];
    }
    cfg.wifiNets[0] = entry;
    cfg.wifiActiveIdx = 0;
    syncActiveWifiFields(cfg);
    return true;
  }

  if (!isValidWifiPass(safePass)) return false;
  strncpy(entry.pass, safePass, sizeof(entry.pass) - 1);

  const uint8_t oldCnt = (cfg.wifiNetCount <= WIFI_MAX_NETWORKS) ? cfg.wifiNetCount : WIFI_MAX_NETWORKS;
  const uint8_t newCnt = (oldCnt < WIFI_MAX_NETWORKS) ? (uint8_t)(oldCnt + 1U) : WIFI_MAX_NETWORKS;
  for (int i = (int)newCnt - 1; i > 0; --i) {
    cfg.wifiNets[i] = cfg.wifiNets[i - 1];
  }
  cfg.wifiNets[0] = entry;
  cfg.wifiNetCount = newCnt;
  cfg.wifiActiveIdx = 0;
  syncActiveWifiFields(cfg);
  return true;
}

bool ConfigManager::selectWifiNetwork(AppConfig& cfg, const char* ssid) {
  const int idx = findWifiNetwork(cfg, ssid);
  if (idx < 0) return false;
  if (idx > 0) {
    const WifiNetworkEntry chosen = cfg.wifiNets[idx];
    for (int i = idx; i > 0; --i) {
      cfg.wifiNets[i] = cfg.wifiNets[i - 1];
    }
    cfg.wifiNets[0] = chosen;
  }
  cfg.wifiActiveIdx = 0;
  syncActiveWifiFields(cfg);
  return true;
}

bool ConfigManager::deleteWifiNetwork(AppConfig& cfg, const char* ssid) {
  const int idx = findWifiNetwork(cfg, ssid);
  if (idx < 0) return false;
  const uint8_t cnt = (cfg.wifiNetCount <= WIFI_MAX_NETWORKS) ? cfg.wifiNetCount : WIFI_MAX_NETWORKS;
  for (uint8_t i = (uint8_t)idx; i + 1U < cnt; ++i) {
    cfg.wifiNets[i] = cfg.wifiNets[i + 1U];
  }
  if (cnt > 0) {
    memset(&cfg.wifiNets[cnt - 1U], 0, sizeof(cfg.wifiNets[cnt - 1U]));
    cfg.wifiNetCount = (uint8_t)(cnt - 1U);
  }
  cfg.wifiActiveIdx = 0;
  syncActiveWifiFields(cfg);
  return true;
}

size_t ConfigManager::exportBackupJson(const AppConfig& cfg, char* outBuf, size_t outCap) {
  JsonDocument doc;
  doc["version"]       = 2;
  doc["wifiSsid"]      = cfg.wifiSsid;
  doc["wifiActiveIdx"] = cfg.wifiActiveIdx;
  JsonArray netsArr    = doc["wifiNets"].to<JsonArray>();
  const uint8_t safeCnt = (cfg.wifiNetCount <= WIFI_MAX_NETWORKS) ? cfg.wifiNetCount : WIFI_MAX_NETWORKS;
  for (uint8_t i = 0; i < safeCnt; ++i) {
    if (cfg.wifiNets[i].ssid[0] != '\0') {
      netsArr.add(cfg.wifiNets[i].ssid);
    }
  }
  doc["darkMode"]    = cfg.darkMode;
  doc["watchface"]   = cfg.watchface;
  doc["buzzerEn"]    = cfg.buzzerEnabled;
  doc["buzzerTone"]  = cfg.buzzerTone;
  doc["scrTimeout"]  = cfg.screenTimeout;
  doc["autoBri"]     = cfg.autoBrightness;
  doc["manBri"]      = cfg.manualBrightness;
  doc["tftRot"]      = cfg.tftRotation;
  doc["ledPreset"]   = cfg.ledPreset;
  doc["ledBri"]      = cfg.ledBrightness;
  doc["ledR"]        = cfg.ledCustomR;
  doc["ledG"]        = cfg.ledCustomG;
  doc["ledB"]        = cfg.ledCustomB;
  doc["nightEn"]     = cfg.nightModeEnabled;
  doc["nightStart"]  = cfg.nightStartHour;
  doc["nightEnd"]    = cfg.nightEndHour;
  doc["windDownEn"]  = cfg.windDownEnabled;
  doc["pomoMin"]     = cfg.pomoMinutes;
  doc["pomoCyc"]     = cfg.pomoCycles;
  doc["pomoBrk"]     = cfg.pomoShortBreak;
  doc["pomoLng"]     = cfg.pomoLongBreak;
  doc["pomoCnt"]     = cfg.pomoLongEvery;
  doc["alrSnz"]      = cfg.alarmSnoozeMin;
  doc["alrSun"]      = cfg.alarmSunriseMin;
  JsonArray alrArr   = doc["alarms"].to<JsonArray>();
  for (uint8_t i = 0; i < ALARM_SLOT_COUNT; ++i) {
    JsonObject a = alrArr.add<JsonObject>();
    a["en"] = cfg.alarms[i].enabled;
    a["h"]  = cfg.alarms[i].hour;
    a["m"]  = cfg.alarms[i].minute;
    a["d"]  = cfg.alarms[i].daysMask;
  }
  doc["weatherLat"]  = cfg.weatherLat;
  doc["weatherLon"]  = cfg.weatherLon;
  doc["weatherCity"] = cfg.weatherCity;
  doc["webhookUrl"]  = cfg.webhookUrl;
  doc["whPomoStart"] = cfg.whPomoStart;
  doc["whPomoEnd"]   = cfg.whPomoEnd;
  doc["whAlarm"]     = cfg.whAlarmStart;
  doc["calRem10m"]   = cfg.calReminder10m;

  return serializeJsonPretty(doc, outBuf, outCap);
}

bool ConfigManager::importBackupJson(const char* jsonStr, AppConfig& cfg,
                                     bool& outWifiChanged, bool& outWeatherChanged, bool& outRotChanged) {
  outWifiChanged = false;
  outWeatherChanged = false;
  outRotChanged = false;
  if (!jsonStr || !jsonStr[0]) return false;

  JsonDocument doc;
  if (deserializeJson(doc, jsonStr)) {
    return false;
  }

  if (doc["darkMode"].is<bool>())   cfg.darkMode = doc["darkMode"].as<bool>();
  if (doc["watchface"].is<int>()) {
    const int wf = doc["watchface"].as<int>();
    cfg.watchface = (wf >= 0 && wf < WF_COUNT) ? (uint8_t)wf : (uint8_t)WF_BRAUN;
  }
  if (doc["buzzerEn"].is<bool>())   cfg.buzzerEnabled = doc["buzzerEn"].as<bool>();
  if (doc["buzzerTone"].is<int>()) {
    const int bt = doc["buzzerTone"].as<int>();
    if (bt >= 0 && bt < BUZZ_TONE_COUNT) cfg.buzzerTone = (uint8_t)bt;
  }
  if (doc["scrTimeout"].is<int>()) {
    const int st = doc["scrTimeout"].as<int>();
    if (st >= 0 && st < SCR_TO_COUNT) cfg.screenTimeout = (uint8_t)st;
  }
  if (doc["autoBri"].is<bool>())    cfg.autoBrightness = doc["autoBri"].as<bool>();
  if (doc["manBri"].is<int>())      cfg.manualBrightness = (uint8_t)constrain(doc["manBri"].as<int>(), 20, 255);

  if (doc["tftRot"].is<int>()) {
    const uint8_t nr = (doc["tftRot"].as<int>() == 3) ? 3 : 1;
    if (nr != cfg.tftRotation) {
      cfg.tftRotation = nr;
      outRotChanged = true;
    }
  }

  if (doc["ledPreset"].is<int>()) {
    const int p = doc["ledPreset"].as<int>();
    if (p >= 0 && p < LED_PRESET_COUNT) cfg.ledPreset = (uint8_t)p;
  }
  if (doc["ledBri"].is<int>()) cfg.ledBrightness = (uint8_t)constrain(doc["ledBri"].as<int>(), 5, LED_MAX_SAFE_BRIGHTNESS);
  if (doc["ledR"].is<int>())   cfg.ledCustomR = (uint8_t)constrain(doc["ledR"].as<int>(), 0, 255);
  if (doc["ledG"].is<int>())   cfg.ledCustomG = (uint8_t)constrain(doc["ledG"].as<int>(), 0, 255);
  if (doc["ledB"].is<int>())   cfg.ledCustomB = (uint8_t)constrain(doc["ledB"].as<int>(), 0, 255);

  if (doc["nightEn"].is<bool>())    cfg.nightModeEnabled = doc["nightEn"].as<bool>();
  if (doc["nightStart"].is<int>())  cfg.nightStartHour = (uint8_t)constrain(doc["nightStart"].as<int>(), 0, 23);
  if (doc["nightEnd"].is<int>())    cfg.nightEndHour = (uint8_t)constrain(doc["nightEnd"].as<int>(), 0, 23);
  if (doc["windDownEn"].is<bool>()) cfg.windDownEnabled = doc["windDownEn"].as<bool>();

  if (doc["pomoMin"].is<int>())  cfg.pomoMinutes    = (uint8_t)constrain(doc["pomoMin"].as<int>(), 5, 60);
  if (doc["pomoCyc"].is<bool>()) cfg.pomoCycles     = doc["pomoCyc"].as<bool>();
  if (doc["pomoBrk"].is<int>())  cfg.pomoShortBreak = (uint8_t)constrain(doc["pomoBrk"].as<int>(), 1, 15);
  if (doc["pomoLng"].is<int>())  cfg.pomoLongBreak  = (uint8_t)constrain(doc["pomoLng"].as<int>(), 5, 45);
  if (doc["pomoCnt"].is<int>())  cfg.pomoLongEvery  = (uint8_t)constrain(doc["pomoCnt"].as<int>(), 2, 8);

  if (doc["alrSnz"].is<int>()) cfg.alarmSnoozeMin  = sanitizeSnoozeMin(doc["alrSnz"].as<int>());
  if (doc["alrSun"].is<int>()) cfg.alarmSunriseMin = sanitizeSunriseMin(doc["alrSun"].as<int>());
  if (doc["alarms"].is<JsonArrayConst>()) {
    JsonArrayConst alrArr = doc["alarms"].as<JsonArrayConst>();
    uint8_t idx = 0;
    for (JsonObjectConst a : alrArr) {
      if (idx >= ALARM_SLOT_COUNT) break;
      if (a["en"].is<bool>()) cfg.alarms[idx].enabled  = a["en"].as<bool>();
      if (a["h"].is<int>())   cfg.alarms[idx].hour     = (uint8_t)constrain(a["h"].as<int>(), 0, 23);
      if (a["m"].is<int>())   cfg.alarms[idx].minute   = (uint8_t)constrain(a["m"].as<int>(), 0, 59);
      if (a["d"].is<int>())   cfg.alarms[idx].daysMask = (uint8_t)(a["d"].as<int>() & 0x7F);
      idx++;
    }
  } else {
    // Retrocompatibilità con backup v1 (singola sveglia)
    if (doc["alarmEn"].is<bool>()) cfg.alarms[0].enabled = doc["alarmEn"].as<bool>();
    if (doc["alarmH"].is<int>())   cfg.alarms[0].hour    = (uint8_t)constrain(doc["alarmH"].as<int>(), 0, 23);
    if (doc["alarmM"].is<int>())   cfg.alarms[0].minute  = (uint8_t)constrain(doc["alarmM"].as<int>(), 0, 59);
  }

  if (doc["weatherLat"].is<float>() && doc["weatherLon"].is<float>()) {
    const float lat = doc["weatherLat"].as<float>();
    const float lon = doc["weatherLon"].as<float>();
    if (fabsf(lat - cfg.weatherLat) > 0.0005f || fabsf(lon - cfg.weatherLon) > 0.0005f) {
      cfg.weatherLat = lat;
      cfg.weatherLon = lon;
      outWeatherChanged = true;
    }
  }
  if (doc["weatherCity"].is<const char*>()) {
    const char* city = doc["weatherCity"].as<const char*>();
    if (city && city[0]) {
      strncpy(cfg.weatherCity, city, sizeof(cfg.weatherCity) - 1);
      cfg.weatherCity[sizeof(cfg.weatherCity) - 1] = '\0';
    }
  }

  if (doc["webhookUrl"].is<const char*>()) {
    const char* wh = doc["webhookUrl"].as<const char*>();
    if (wh) {
      strncpy(cfg.webhookUrl, wh, sizeof(cfg.webhookUrl) - 1);
      cfg.webhookUrl[sizeof(cfg.webhookUrl) - 1] = '\0';
    }
  }
  if (doc["whPomoStart"].is<bool>()) cfg.whPomoStart = doc["whPomoStart"].as<bool>();
  if (doc["whPomoEnd"].is<bool>())   cfg.whPomoEnd = doc["whPomoEnd"].as<bool>();
  if (doc["whAlarm"].is<bool>())     cfg.whAlarmStart = doc["whAlarm"].as<bool>();
  if (doc["calRem10m"].is<bool>())   cfg.calReminder10m = doc["calRem10m"].as<bool>();

  if (doc["wifiNets"].is<JsonArrayConst>()) {
    WifiNetworkEntry oldNets[WIFI_MAX_NETWORKS];
    memcpy(oldNets, cfg.wifiNets, sizeof(oldNets));
    const uint8_t oldCnt = (cfg.wifiNetCount <= WIFI_MAX_NETWORKS) ? cfg.wifiNetCount : WIFI_MAX_NETWORKS;
    char oldActiveSsid[33] = {0};
    char oldActivePass[65] = {0};
    strncpy(oldActiveSsid, cfg.wifiSsid, sizeof(oldActiveSsid) - 1);
    strncpy(oldActivePass, cfg.wifiPass, sizeof(oldActivePass) - 1);

    WifiNetworkEntry newNets[WIFI_MAX_NETWORKS];
    memset(newNets, 0, sizeof(newNets));
    uint8_t newCnt = 0;

    JsonArrayConst netsArr = doc["wifiNets"].as<JsonArrayConst>();
    for (JsonVariantConst v : netsArr) {
      if (newCnt >= WIFI_MAX_NETWORKS) break;
      const char* ns = nullptr;
      const char* np = nullptr;
      if (v.is<const char*>()) {
        ns = v.as<const char*>();
      } else if (v.is<JsonObjectConst>()) {
        JsonObjectConst obj = v.as<JsonObjectConst>();
        if (obj["ssid"].is<const char*>()) ns = obj["ssid"].as<const char*>();
        if (obj["pass"].is<const char*>()) np = obj["pass"].as<const char*>();
      }
      if (!isValidWifiSsid(ns)) continue;

      bool dup = false;
      for (uint8_t k = 0; k < newCnt; ++k) {
        if (strcmp(newNets[k].ssid, ns) == 0) {
          dup = true;
          break;
        }
      }
      if (dup) continue;

      strncpy(newNets[newCnt].ssid, ns, sizeof(newNets[newCnt].ssid) - 1);

      // Preserva sempre la password già salvata in NVS se lo SSID combacia
      int existingIdx = -1;
      for (uint8_t m = 0; m < oldCnt; ++m) {
        if (strcmp(oldNets[m].ssid, ns) == 0) {
          existingIdx = (int)m;
          break;
        }
      }
      if (np && np[0] != '\0' && isValidWifiPass(np)) {
        strncpy(newNets[newCnt].pass, np, sizeof(newNets[newCnt].pass) - 1);
      } else if (existingIdx >= 0) {
        strncpy(newNets[newCnt].pass, oldNets[existingIdx].pass, sizeof(newNets[newCnt].pass) - 1);
      }
      newCnt++;
    }

    if (newCnt > 0) {
      memcpy(cfg.wifiNets, newNets, sizeof(cfg.wifiNets));
      cfg.wifiNetCount = newCnt;
      uint8_t nextAct = 0;
      if (doc["wifiActiveIdx"].is<int>()) {
        const int ai = doc["wifiActiveIdx"].as<int>();
        if (ai >= 0 && ai < (int)newCnt) nextAct = (uint8_t)ai;
      } else if (doc["wifiSsid"].is<const char*>()) {
        const int idx = findWifiNetwork(cfg, doc["wifiSsid"].as<const char*>());
        if (idx >= 0) nextAct = (uint8_t)idx;
      }
      cfg.wifiActiveIdx = nextAct;
      syncActiveWifiFields(cfg);

      if (strcmp(cfg.wifiSsid, oldActiveSsid) != 0 || strcmp(cfg.wifiPass, oldActivePass) != 0) {
        outWifiChanged = true;
      }
    }
  } else if (doc["wifiSsid"].is<const char*>() && doc["wifiPass"].is<const char*>()) {
    const char* ns = doc["wifiSsid"].as<const char*>();
    const char* np = doc["wifiPass"].as<const char*>();
    if (ns && ns[0] && np && np[0]) {
      if (strcmp(ns, cfg.wifiSsid) != 0 || strcmp(np, cfg.wifiPass) != 0) {
        if (upsertWifiNetwork(cfg, ns, np, false)) {
          outWifiChanged = true;
        }
      }
    }
  }

  return true;
}
