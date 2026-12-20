#include "config_manager.h"

#include <ArduinoJson.h>
#include <Preferences.h>
#include <math.h>
#include <string.h>

// Namespace NVS <= 15 caratteri (limite ESP-IDF NVS)
static const char* const NVS_NS = "deskclock_v1";

// Credenziali Wi-Fi predefinite al primissimo avvio (modificabili da Captive Portal / WebApp)
static const char* const DEFAULT_WIFI_SSID = "Wing-Fibra";
static const char* const DEFAULT_WIFI_PASS = "baggiocostantinis18082001";

void ConfigManager::setDefaults(AppConfig& cfg) {
  memset(&cfg, 0, sizeof(cfg));

  strncpy(cfg.wifiSsid, DEFAULT_WIFI_SSID, sizeof(cfg.wifiSsid) - 1);
  strncpy(cfg.wifiPass, DEFAULT_WIFI_PASS, sizeof(cfg.wifiPass) - 1);

  cfg.darkMode         = false;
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

  cfg.alarmEnabled     = false;
  cfg.alarmHour        = 7;
  cfg.alarmMinute      = 30;

  // Coordinate default: Castelfranco Veneto
  cfg.weatherLat       = 45.6710f;
  cfg.weatherLon       = 11.9277f;
  strncpy(cfg.weatherCity, "Castelfranco V.", sizeof(cfg.weatherCity) - 1);

  cfg.webhookUrl[0]    = '\0';
  cfg.whPomoStart      = false;
  cfg.whPomoEnd        = true;
  cfg.whAlarmStart     = false;
}

void ConfigManager::load(AppConfig& cfg) {
  setDefaults(cfg);

  Preferences prefs;
  if (!prefs.begin(NVS_NS, true)) {
    return;
  }

  if (prefs.isKey("ssid")) {
    prefs.getString("ssid", cfg.wifiSsid, sizeof(cfg.wifiSsid));
  }
  if (prefs.isKey("pass")) {
    prefs.getString("pass", cfg.wifiPass, sizeof(cfg.wifiPass));
  }

  cfg.darkMode         = prefs.getBool("dark", cfg.darkMode);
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

  cfg.alarmEnabled     = prefs.getBool("alrm", cfg.alarmEnabled);
  cfg.alarmHour        = prefs.getUChar("alrh", cfg.alarmHour) % 24;
  cfg.alarmMinute      = prefs.getUChar("alrmn", cfg.alarmMinute) % 60;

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

  putBoolIfChanged(prefs, "dark", cfg.darkMode);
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

  putBoolIfChanged(prefs, "alrm", cfg.alarmEnabled);
  putUCharIfChanged(prefs, "alrh", cfg.alarmHour);
  putUCharIfChanged(prefs, "alrmn", cfg.alarmMinute);

  putFloatIfChanged(prefs, "wlat", cfg.weatherLat);
  putFloatIfChanged(prefs, "wlon", cfg.weatherLon);
  putStringIfChanged(prefs, "wcity", cfg.weatherCity);

  putStringIfChanged(prefs, "whurl", cfg.webhookUrl);
  putBoolIfChanged(prefs, "whps", cfg.whPomoStart);
  putBoolIfChanged(prefs, "whpe", cfg.whPomoEnd);
  putBoolIfChanged(prefs, "whal", cfg.whAlarmStart);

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

size_t ConfigManager::exportBackupJson(const AppConfig& cfg, char* outBuf, size_t outCap) {
  JsonDocument doc;
  doc["version"]     = 1;
  doc["wifiSsid"]    = cfg.wifiSsid;
  doc["darkMode"]    = cfg.darkMode;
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
  doc["alarmEn"]     = cfg.alarmEnabled;
  doc["alarmH"]      = cfg.alarmHour;
  doc["alarmM"]      = cfg.alarmMinute;
  doc["weatherLat"]  = cfg.weatherLat;
  doc["weatherLon"]  = cfg.weatherLon;
  doc["weatherCity"] = cfg.weatherCity;
  doc["webhookUrl"]  = cfg.webhookUrl;
  doc["whPomoStart"] = cfg.whPomoStart;
  doc["whPomoEnd"]   = cfg.whPomoEnd;
  doc["whAlarm"]     = cfg.whAlarmStart;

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

  if (doc["pomoMin"].is<int>()) cfg.pomoMinutes = (uint8_t)constrain(doc["pomoMin"].as<int>(), 5, 60);

  if (doc["alarmEn"].is<bool>()) cfg.alarmEnabled = doc["alarmEn"].as<bool>();
  if (doc["alarmH"].is<int>())   cfg.alarmHour = (uint8_t)constrain(doc["alarmH"].as<int>(), 0, 23);
  if (doc["alarmM"].is<int>())   cfg.alarmMinute = (uint8_t)constrain(doc["alarmM"].as<int>(), 0, 59);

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

  if (doc["wifiSsid"].is<const char*>() && doc["wifiPass"].is<const char*>()) {
    const char* ns = doc["wifiSsid"].as<const char*>();
    const char* np = doc["wifiPass"].as<const char*>();
    if (ns && ns[0] && np && np[0]) {
      if (strcmp(ns, cfg.wifiSsid) != 0 || strcmp(np, cfg.wifiPass) != 0) {
        strncpy(cfg.wifiSsid, ns, sizeof(cfg.wifiSsid) - 1);
        cfg.wifiSsid[sizeof(cfg.wifiSsid) - 1] = '\0';
        strncpy(cfg.wifiPass, np, sizeof(cfg.wifiPass) - 1);
        cfg.wifiPass[sizeof(cfg.wifiPass) - 1] = '\0';
        outWifiChanged = true;
      }
    }
  }

  return true;
}
