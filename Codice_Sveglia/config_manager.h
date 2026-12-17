#ifndef CONFIG_MANAGER_H
#define CONFIG_MANAGER_H

#include <Arduino.h>
#include <stdint.h>

enum LedPreset : uint8_t {
  LED_PRESET_WARM_BRAUN = 0,
  LED_PRESET_FOCUS_ORANGE = 1,
  LED_PRESET_RELAX_BLUE = 2,
  LED_PRESET_RAINBOW = 3,
  LED_PRESET_CUSTOM_WEB = 4,
  LED_PRESET_OFF = 5,
  LED_PRESET_COUNT = 6
};

struct AppConfig {
  // Wi-Fi
  char wifiSsid[33];
  char wifiPass[65];

  // Sistema & Display
  bool darkMode;
  bool buzzerEnabled;
  bool autoBrightness;
  uint8_t manualBrightness; // 20..255
  uint8_t tftRotation;      // 1 o 3

  // LED WS2812B
  uint8_t ledPreset;        // LedPreset
  uint8_t ledBrightness;    // 5..255
  uint8_t ledCustomR;
  uint8_t ledCustomG;
  uint8_t ledCustomB;

  // Modalità Notte (spegne LED e suoni)
  bool nightModeEnabled;
  uint8_t nightStartHour;   // 0..23 (default 23)
  uint8_t nightEndHour;     // 0..23 (default 7)

  // Pomodoro
  uint8_t pomoMinutes;      // 5..60

  // Sveglia
  bool alarmEnabled;
  uint8_t alarmHour;        // 0..23
  uint8_t alarmMinute;      // 0..59

  // Meteo Open-Meteo
  float weatherLat;
  float weatherLon;
  char weatherCity[24];
};

class ConfigManager {
public:
  void setDefaults(AppConfig& cfg);
  void load(AppConfig& cfg);
  bool save(const AppConfig& cfg);

  static bool isInNightWindow(const AppConfig& cfg, uint8_t currentHour);
};

#endif // CONFIG_MANAGER_H
