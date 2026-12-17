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

  // Modalità Notte & Wind-Down (tramonto 30 min prima)
  bool nightModeEnabled;
  uint8_t nightStartHour;   // 0..23 (default 23)
  uint8_t nightEndHour;     // 0..23 (default 7)
  bool windDownEnabled;     // sfuma LED verso ambra/rosso 30 min prima della notte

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

  // Webhook IoT (opzionale, disattivo se vuoto)
  char webhookUrl[129];
  bool whPomoStart;
  bool whPomoEnd;
  bool whAlarmStart;
};

class ConfigManager {
public:
  void setDefaults(AppConfig& cfg);
  void load(AppConfig& cfg);
  bool save(const AppConfig& cfg);

  static bool isInNightWindow(const AppConfig& cfg, uint8_t currentHour);

  // Restituisce 0.0 se fuori dal Wind-Down, oppure 0.0..1.0 nei 30 min prima di nightStartHour
  static float calcWindDownProgress(const AppConfig& cfg, bool hasValidTime,
                                    uint8_t hour, uint8_t minute, uint8_t second);

  // Serializza tutte le impostazioni in JSON per Backup (esclude wifiPass per sicurezza)
  static size_t exportBackupJson(const AppConfig& cfg, char* outBuf, size_t outCap);

  // Ripristina impostazioni da JSON di Backup, validando i range (preserva Wi-Fi se non presente)
  static bool importBackupJson(const char* jsonStr, AppConfig& cfg,
                               bool& outWifiChanged, bool& outWeatherChanged, bool& outRotChanged);
};

#endif // CONFIG_MANAGER_H
