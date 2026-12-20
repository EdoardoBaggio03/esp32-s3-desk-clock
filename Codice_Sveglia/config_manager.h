#ifndef CONFIG_MANAGER_H
#define CONFIG_MANAGER_H

#include <Arduino.h>
#include <stdint.h>

// Limite sicuro luminosità LED WS2812B (13 LED) per evitare cali di tensione sui 5V / brownout
static constexpr uint8_t LED_MAX_SAFE_BRIGHTNESS = 180;

enum LedPreset : uint8_t {
  LED_PRESET_WARM_BRAUN   = 0,
  LED_PRESET_FOCUS_ORANGE = 1,
  LED_PRESET_RELAX_BLUE   = 2,
  LED_PRESET_RAINBOW      = 3,
  LED_PRESET_CUSTOM_WEB   = 4,
  LED_PRESET_OFF          = 5,
  LED_PRESET_BREATHING    = 6,
  LED_PRESET_COMET        = 7,
  LED_PRESET_FIRE         = 8,
  LED_PRESET_AURORA       = 9,
  LED_PRESET_SUNSET       = 10,
  LED_PRESET_TWINKLE      = 11,
  LED_PRESET_COLOR_WIPE   = 12,
  LED_PRESET_COUNT        = 13
};

enum ScreenTimeout : uint8_t {
  SCR_TO_30S   = 0,
  SCR_TO_1M    = 1,  // Default: 1 minuto
  SCR_TO_2M    = 2,
  SCR_TO_5M    = 3,
  SCR_TO_10M   = 4,
  SCR_TO_NEVER = 5,
  SCR_TO_COUNT = 6
};

enum BuzzerTone : uint8_t {
  BUZZ_TONE_CLASSIC = 0,  // Beep singolo cadenzato
  BUZZ_TONE_DOUBLE  = 1,  // Doppio beep rapido con pausa
  BUZZ_TONE_DIGITAL = 2,  // 4 bip veloci stile Casio
  BUZZ_TONE_RISING  = 3,  // Frequenza crescente progressiva
  BUZZ_TONE_MELODY  = 4,  // Arpeggio morbido
  BUZZ_TONE_SIREN   = 5,  // Oscillazione continua
  BUZZ_TONE_COUNT   = 6
};

struct AppConfig {
  // Wi-Fi
  char wifiSsid[33];
  char wifiPass[65];

  // Sistema & Display
  bool darkMode;
  bool buzzerEnabled;
  uint8_t buzzerTone;       // BuzzerTone (0..BUZZ_TONE_COUNT-1)
  uint8_t screenTimeout;    // ScreenTimeout (0..SCR_TO_COUNT-1)
  bool autoBrightness;
  uint8_t manualBrightness; // 20..255
  uint8_t tftRotation;      // 1 o 3

  // LED WS2812B (13 LED)
  uint8_t ledPreset;        // LedPreset
  uint8_t ledBrightness;    // 5..LED_MAX_SAFE_BRIGHTNESS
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

  // Restituisce il timeout schermo in millisecondi (0 = Mai)
  static unsigned long screenTimeoutMs(uint8_t mode);

  // True se il preset LED richiede animazione continua (~45 FPS)
  static bool isAnimatedLedPreset(uint8_t preset);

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
