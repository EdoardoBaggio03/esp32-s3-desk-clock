#include "config_manager.h"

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

  cfg.pomoMinutes      = 25;

  cfg.alarmEnabled     = false;
  cfg.alarmHour        = 7;
  cfg.alarmMinute      = 30;

  // Coordinate default: Castelfranco Veneto
  cfg.weatherLat       = 45.6710f;
  cfg.weatherLon       = 11.9277f;
  strncpy(cfg.weatherCity, "Castelfranco V.", sizeof(cfg.weatherCity) - 1);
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
  cfg.autoBrightness   = prefs.getBool("autol", cfg.autoBrightness);
  cfg.manualBrightness = prefs.getUChar("manb", cfg.manualBrightness);
  cfg.tftRotation      = prefs.getUChar("rot", cfg.tftRotation);
  if (cfg.tftRotation != 1 && cfg.tftRotation != 3) cfg.tftRotation = 1;

  cfg.ledPreset        = prefs.getUChar("lpre", cfg.ledPreset);
  if (cfg.ledPreset >= LED_PRESET_COUNT) cfg.ledPreset = LED_PRESET_WARM_BRAUN;
  cfg.ledBrightness    = prefs.getUChar("lbri", cfg.ledBrightness);
  cfg.ledCustomR       = prefs.getUChar("ledr", cfg.ledCustomR);
  cfg.ledCustomG       = prefs.getUChar("ledg", cfg.ledCustomG);
  cfg.ledCustomB       = prefs.getUChar("ledb", cfg.ledCustomB);

  cfg.nightModeEnabled = prefs.getBool("nmod", cfg.nightModeEnabled);
  cfg.nightStartHour   = prefs.getUChar("nsta", cfg.nightStartHour) % 24;
  cfg.nightEndHour     = prefs.getUChar("nend", cfg.nightEndHour) % 24;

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
  char cur[65];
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

  putUCharIfChanged(prefs, "pomo", cfg.pomoMinutes);

  putBoolIfChanged(prefs, "alrm", cfg.alarmEnabled);
  putUCharIfChanged(prefs, "alrh", cfg.alarmHour);
  putUCharIfChanged(prefs, "alrmn", cfg.alarmMinute);

  putFloatIfChanged(prefs, "wlat", cfg.weatherLat);
  putFloatIfChanged(prefs, "wlon", cfg.weatherLon);
  putStringIfChanged(prefs, "wcity", cfg.weatherCity);

  prefs.end();
  return true;
}

bool ConfigManager::isInNightWindow(const AppConfig& cfg, uint8_t currentHour) {
  if (!cfg.nightModeEnabled) return false;
  if (cfg.nightStartHour == cfg.nightEndHour) return false;
  if (cfg.nightStartHour < cfg.nightEndHour) {
    return (currentHour >= cfg.nightStartHour && currentHour < cfg.nightEndHour);
  }
  // Fascia a cavallo di mezzanotte (es. 23:00 -> 07:00)
  return (currentHour >= cfg.nightStartHour || currentHour < cfg.nightEndHour);
}
